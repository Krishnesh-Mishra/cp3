---
title: "Workers: file and inline entries"
---
A `Worker` starts a program on its own thread. Its entry point and channel types determine which messages the creator can send and receive.

## Give a worker a request protocol

Import `Worker` and `Thread` from `std/concurrency`. Define a protocol with the
directions you need. A `request` type goes with a `response` type. `messageIn`
and `messageOut` describe independent streams. `closeResult` describes the
answer from an orderly shutdown.

```ts
import console from "std/console";
import { Worker, Thread } from "std/concurrency";

interface Calculator {
    request: f64;
    response: f64;
    messageOut: string;
    closeResult: f64;
}

const worker = new Worker((thread: Thread<Calculator>) => {
    let count = 0;
    thread.onRequest(async (request) => {
        await sleep(request.data);
        count++;
        thread.postMessage("progress");
        request.return(request.data * 2);
    });
    thread.onClose(() => count);
});
let messages = 0;
worker.on("message", (text) => {
    messages++;
});
await worker.ready;
const slow = worker.request(30);
const fast = worker.request(1);
const first = await slow;
const second = await fast;
console.log(first);
console.log(second);
console.log(messages);
const total = await worker.close();
console.log(total);
```

The faster request can finish first. Each promise receives its own reply, so
the creator prints `60`, `2`, the two progress messages counted together, and
the final count `2`. The same typed entry can be the default export of a worker
file. Use one `thread.onRequest` handler. Dispatch on the request data inside
it when the protocol has several operations.

Register stream listeners with `thread.on("message", ...)` and `worker.on("message", ...)`.
A `postMessage` in either direction leaves the request promises alone. See
[worker lifecycle](./03-workers-lifecycle.md) for delayed replies and stopping.

## Two-type channels

The following examples use the earlier `Thread<In, Out>` channel form. Use the
single protocol type above to separate requests from ordinary messages.

## Definitions

1. **A worker** runs on its own OS thread, with its own event loop and module state. Imported modules are compiled once per executable, and their ordinary module variables have separate storage for each worker.
2. **An entry** is the code a worker starts from. There are exactly two shapes: a **file entry** (a module path whose default export is the entry arrow) and an **inline entry** (an arrow passed directly to `new Worker(...)`, from which the compiler synthesises a unit).
3. **A channel** is the typed message path between a worker and its creator. Its types are declared once, on the worker entry: `Thread<In, Out>`, where `In` travels creator→worker and `Out` travels worker→creator. `undefined` in a direction means no values travel that way.
4. **A handle** is the creator-side object `new Worker(...)` returns. It is *owning* and *move-only*: while a handle lives in a suspended frame, its worker lives; when the handle is destroyed, the worker terminates. (Retention — where a handle may live — is next page's main subject.)
5. **A payload** is a message value. Ordinary payloads are deep-copied value types: numbers, strings, booleans, arrays, records, enums, and unions/options of those. Explicit sharing through atomic buffers and explicit message-port transfers have their own rules. Live sockets, promises and functions cannot cross as ordinary messages.

## The mechanism in one paragraph

`new Worker(...)` starts a worker immediately — there is no `.start()` — on a new OS thread with a fresh event loop. The entry arrow runs once, there. The creator keeps a handle; the two sides exchange payloads over a FIFO channel, each value deep-copied into the receiver's memory on crossing. A throw inside the worker surfaces on the creator side as an `"error"` event (and rejects any pending `request`) instead of crashing the creator. `terminate()` ends the worker and is idempotent. Nothing else is shared: no module state, no globals, no captured variables, no live objects. Everything the worker needs — imports, clients, caches — it creates itself, inside its own execution.

## The two spellings of `new Worker(...)`

Use `new Worker(...)` directly or import `Worker` and `Thread` from `"std/concurrency"`. Keep their declared names so the compiler can recognize the worker entry and check its channel types.

### File workers: `new Worker("./impl.cp3")`

The path is a string literal resolved **beside the file containing the `new Worker(...)` site** — including when that site lives in an imported wrapper module (the supervisor example's cluster wrapper spawns `"../app.cp3"` beside the wrapper, and this works from the supervisor entry two directories away). The target file must default-export one arrow whose single parameter is annotated `thread: Thread<In, Out>`. That arrow is the entry point: it runs once, on the worker's thread. It must not be `async`, and it takes no type arguments.

```ts
// impl.cp3 — the worker entry. Doubles whatever arrives.
export default (thread: Thread<f64, f64>) => {
  thread.on("message", (data) => {
    thread.postMessage(data * 2);
  });
};
```

```ts
// main.cp3 — the creator side.
import console from "std/console";

const w = new Worker("./impl.cp3");
console.log(`${await w.request(14)}`); // prints: 28
w.terminate();
```

Rules of the entry file, all checked at the boundary:

- Exactly one default-exported arrow, with the `Thread<In, Out>` annotation present. An unannotated inline entry is refused — the checker must know the channel types before it can check the boundary, and there is nothing to infer them from.
- The entry arrow is not `async`. The worker's own loop drives its handlers; `async` entry code is a boundary refusal (`CP3914` family behaviour — see the diagnostic note below).
- The module path must be a string literal at the `new Worker` site. A computed path is refused at check time: the compiler resolves and checks the entry unit at compile time, so a runtime-computed filename has nothing to check against.
- Module-level state in the entry file is re-initialised per worker (chapter 1's replay, applied to workers). Two workers started from the same file — or twenty — each get their own copy of every module-level variable, cache, and client the file creates. The entry file that expects the creator to have "set up" its state will find empty islands (chapter 1).
- Everything the worker needs, it imports and creates itself. A file worker is a program, not a closure: read it, check it, and reuse it on its own terms. This is what makes file workers the right shape for anything with its own imports, clients, routes, or lifecycle — the supervisor example's `app.cp3` is an ordinary server program that happens to also answer a startup ping on its channel.

A record-payload variant, in the exact shape the test suite pins (`worker_sum_impl`): the annotation names an object type, and payloads check against it structurally on both sides:

```ts
// impl.cp3 — echoes the `a` field back.
export default (thread: Thread<{ a: f64 }, f64>) => {
  thread.on("message", (data) => {
    thread.postMessage(data.a);
  });
};
```

```ts
// main.cp3
const w = new Worker("./impl.cp3");
const result = await w.request({ a: 42 }); // result: 42 (f64)
w.terminate();
```

### Inline workers: `new Worker((thread: Thread<In, Out>) => { ... })`

The arrow *is* the entry; the compiler synthesises a unit for it with **no enclosing locals**. That last clause is a checked rule, not advice: an inline arrow that reads or writes variables from the enclosing scope is rejected, because those variables live on another loop (chapter 1) and cannot be captured across the boundary. Helper *functions* defined at module level in the creator file may be called, as the suite's `worker_all_all` case shows (`triple` below is called inside the worker body) — but mutable enclosing *state* may not. State the worker needs arrives as payloads, or is created inside the entry.

```ts
import console from "std/console";

function triple(n: f64): f64 {
  return n * 3;
}

const w = new Worker((thread: Thread<f64, f64>) => {
  thread.on("message", (data) => {
    thread.postMessage(triple(data));
  });
});
console.log(`${await w.request(4)}`); // prints: 12
w.terminate();
```

Guidance: inline workers suit small, self-contained computations near their call site — a transformation, a parser, a scoring function with a helper or two. The moment the worker needs its own imports, clients, caches, or routes, it has outgrown the inline shape: move it to a file, where it can be read and checked as a program. When in doubt, file.

## Payloads: deep copies, and what cannot cross

Every value that crosses a channel is **deep-copied** into the receiver's memory. After the crossing, the two sides hold unrelated objects with equal contents. This is not a subtlety; it is the mechanism, and the suite pins it directly — the worker mutates the record it received, and the creator's original is untouched:

```ts
// impl.cp3 — mutates its copy, replies with the mutated value.
export default (thread: Thread<{ value: f64 }, f64>) => {
  thread.on("message", (data) => {
    data.value = 99;
    thread.postMessage(data.value);
  });
};
```

```ts
// main.cp3
import console from "std/console";

const w = new Worker("./impl.cp3");
let data = { value: 1 };
await w.request(data);
console.log(`${data.value}`); // prints: 1 — the creator's copy never changed
w.terminate();
```

Consequences worth internalising:

- **Mutation is local.** "I sent my cache to the worker and it updated it" cannot happen; the worker updated *its* cache-shaped copy, and the reply (if any) is a new value you must fold back yourself. Designs that need shared mutable state are external-store designs (decision guide), not message designs.
- **Identity does not cross.** Two payloads that were the same object on the sending side arrive as two equal-but-unrelated objects on the receiving side. Nothing on the receiving side can ask "is this the same record the creator holds?" — the question has no meaning across a copy boundary.
- **Only copyable values cross.** Numbers, strings, booleans, arrays, records, enums, and unions/options composed of those. What cannot cross — at check time, not runtime — is everything with identity or a live thread attached: **handles** (worker handles, sockets, file/DB handles), **functions/closures** (a closure is code plus captured state from another loop), **promises**, and any aggregate carrying one of those. Sending a function payload is the everyday example of a boundary refusal, and it is refused by design: there is no serialisation of a closure into another loop's memory that could be correct.

If a design finds itself wanting to send a live object — a connected client, a socket, a pool — that want is the signal to change mechanism, not to work around the checker. Live objects are shared, where sharing is granted at all, through `SharedResource` handles (basics page) whose calls forward to an owner thread; worker channels move copies and will never move a live thing. The failure mode of trying is not a type error you can argue with — hand-sharing a raw client across loops produces wedged loops, interleaved protocol bytes, and crashes (see chapter 1).

## The entry contract and its diagnostics

Worker entry shape and payload rules are checked under one diagnostic family, `CP3905`–`CP3916`. Among its refusals: a missing `Thread<In, Out>` annotation; a computed (non-literal) module path; an `async` entry arrow; a payload type that is not copyable (functions included); an enclosing capture in an inline entry; channel-type mismatches between the entry annotation and the payloads actually posted/requested on either side. The full rule set lives with the machinery — the [concurrency reference page](/api-reference/standard-library/concurrency.md) specifies the handle/channel surface, and the error-code pages catalogue each code — but the working rule is simple: **the boundary is checked as a whole, at compile time, before anything runs.** If the checker refuses a worker program, it is refusing a program whose boundary it cannot prove sound; read the refusal as the design review it is.

Two access facts complete the picture:

- Aliased imports are **not** recognised (`Worker as W` fails; the pinned `std_concurrency_aliased_worker` case). The diagnostics never say "you aliased it" — they report that `W` is not a constructor. If a worker site fails that way, check the import spelling first. (`SharedResource` differs here — aliased imports work — because its recognition follows the imported binding; the basics page covers it.)

## Choosing file vs inline

| | File worker | Inline worker |
| --- | --- | --- |
| Entry | Default-exported arrow in its own module | Arrow at the `new Worker` site; compiler synthesises the unit |
| Imports/clients/state | Its own — a full program | Only what the synthesised unit carries; no enclosing locals |
| Reuse | Importable, shareable, testable as a program | One site, near its creator |
| Best for | Servers, workers with clients/routes/lifecycle (the supervisor example) | Small self-contained computations with a helper function or two |

## Common pitfalls

1. **Aliased imports.** `Worker as W` / `Thread as T` are not recognised; the failure surfaces as constructor/member errors (`CP3401` family), never as an aliasing hint. Import exact names or none.
2. **Capturing enclosing locals in an inline worker.** Rejected by design — the variable lives on another loop. Pass the value as a payload, move shared helper *functions* to module level (functions may be called; state may not be captured), or move the worker to a file.
3. **Sending handles, sockets, promises, or functions as payloads.** Payloads are deep-copied values only; non-copyable payloads are compile errors. If the design wants a live object across the boundary, it wants `SharedResource` (next pages) or an external store — not a bigger payload.
4. **Expecting the creator to pre-initialise the worker's state.** Each worker replays its module initialisers and finds empty islands. Everything the worker needs, the worker creates — or receives as payloads.
5. **Computed module paths.** The path must be a literal at the spawn site; a runtime-built filename is refused because the entry unit is checked at compile time.
6. **Annotated-array instinct.** Workers feel like they should collect into a list (`Worker[]`) — they cannot be stored in containers at all. That pitfall, and the suspended-frame retention pattern that replaces it, is the next page's subject.
7. **Unannotated inline entries.** Inference cannot fill in the channel from nothing; the annotation is the contract, not decoration.

## Recap

1. File workers: default-exported non-`async` `Thread<In, Out>` arrow in their own module, path resolved beside the spawn site, state created per worker.
2. Inline workers: synthesised entry, no enclosing locals; module-level helper functions may be called; mutable enclosing state may not.
3. Payloads are deep-copied values (numbers, strings, booleans, arrays, records, enums, unions) — mutation and identity never cross; handles, sockets, promises, and functions cannot cross at all.
4. The boundary is checked whole under `CP3905`–`CP3916`: annotation required, literal path required, copyable payloads required.
5. Keep the declared names when importing worker constructs from `"std/concurrency"`.

## Next step

[Worker messages, lifecycle, and retention](./03-workers-lifecycle.md) — talking over the channel (`postMessage`/`on`/`request`), terminating and draining workers cleanly, keeping handles alive (the `spawnAndHold` pattern), and the supervisor/cluster architecture.
