---
title: Workers and threads, honestly
---
## What this lesson covers

Beyond the `parallel` pool functions sits the lower-level machinery: whole workers running their own entry code on their own threads. This lesson teaches only the honest contract at that boundary -- the ambient names, the two entry shapes, the payload rule, and the checker's refusal family -- and points to the deep pages for everything else. It deliberately invents no message-passing API.

## The words in plain language

- **`Worker`** is an ambient value binding: `new Worker(...)` resolves with no import.
- **`Thread`** is the ambient worker-thread handle type, used in annotations -- most importantly on an inline entry arrow.
- An **entry** is the code a worker starts from: either a module path string, or an inline annotated arrow.
- A **payload** is a value crossing the boundary between your thread and the worker. Payloads are **deep-copied** across that boundary.

## The ambient names and the two entry shapes

```ts
const fromModule = new Worker("./worker_echo_impl.cp3");

const fromInline = new Worker((thread: Thread<f64, f64>) => {
  // Worker-side entry body. The full contract lives in the linked pages.
});
```

Shape only -- the module file and the entry body are taught in the deep pages below. Two things are already visible, and both are enforced:

- The **module-path form** takes a string. It must be a literal path; a computed (non-literal) path is refused at check time.
- The **inline form** takes an arrow whose parameter is annotated `(thread: Thread<A, B>)`. The annotation is not decoration: an unannotated inline entry is refused, because the checker must know the thread handle's shapes before it can check the boundary.

## The payload rule

Values crossing into a worker are deep-copied across the boundary, and the checker enforces that what crosses must be copyable. Teach yourself this much and no more: what you hand a worker is checked as a payload, payloads travel by copy, and a value that cannot be copied -- a function payload is the everyday example -- is refused at check time by design.

## The refusal family: `CP3905` to `CP3916`

Worker entry shape and payload rules are strictly checked under one diagnostic family, `CP3905`-`CP3916`. The family covers, among its refusals:

- a missing annotation on an inline entry arrow;
- a computed (non-literal) module path;
- an **async** entry -- worker entries are not `async` functions;
- a payload that is not copyable, function payloads included;
- an enclosing capture -- worker entry code does not close over your surrounding scope.

Do not memorize a code per refusal: the honest contract is that the boundary is checked as a whole, refusals are compile-time, and the rules behind each diagnostic live with the machinery below. Do not start a worker without reading those rules.

## Where the deep machinery lives

- **[Concurrency](/standard-library/25-concurrency/)** -- the workers deep dive: the worker model, message shapes, and termination rules.
- **[Async and concurrency](/internal-engineering/06-optimization-inventory/02-async-and-promises)** -- the engine-level treatment behind both promises and the thread pool.
- **[Import-free constructors](/language/99-global-builtins/04-import-free-constructors.md)** -- the reference page for the ambient `Worker` and `Thread` names themselves.

If your work splits cleanly over a range, re-read the previous lesson first: `parallel.for`/`reduce`/`run` cover most pool work without ever touching a worker boundary.

## Pitfalls

- Shipping an unannotated inline entry and expecting inference to fill in the thread handle. It is refused by design.
- Building the module path with a computed string. The path must be a literal.
- Sending a function as a payload, or expecting the entry arrow to capture enclosing variables. Both are boundary refusals.
- Improvising a message-passing style from other languages. CP3's shapes are specified in the concurrency pages -- read them before sending anything anywhere.

## Recap

- `Worker` and `Thread` are ambient names; a worker starts from a literal module-path string or an inline arrow annotated `(thread: Thread<A, B>)`.
- Payloads are deep-copied across the boundary and must be copyable.
- The checker enforces the whole contract under `CP3905`-`CP3916` -- unannotated entries, computed paths, async entries, non-copyable payloads, and enclosing captures are all refused at check time.

Next lesson: [Concurrency](/standard-library/25-concurrency/).
