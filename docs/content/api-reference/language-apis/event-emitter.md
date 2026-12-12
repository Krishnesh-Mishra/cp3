---
title: EventEmitter
---
An `EventEmitter` is a publish-subscribe object. Listeners register for named events with `on`; `emit` invokes the listeners registered for an event with the supplied values. The untyped form `new EventEmitter()` accepts any event name and any payload. The typed form `new EventEmitter<Events>()` restricts event names and payloads to those declared in the interface `Events`.

No import is required. The checked-surface rules are treated in [Timers, events, and parallel](/language/99-global-builtins/03-timers-events-and-parallel.md); this page is a lookup table. Payloads are checked only on the typed form.

## Untyped form: `new EventEmitter()`

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `on` | `on(event: string, listener): undefined` | An announcement name and the function to call | `undefined` | Registers the listener; it runs on every matching `emit`. |
| `once` | `once(event: string, listener): undefined` | A name and a function | `undefined` | Like `on`, but the listener is removed after its first run. |
| `off` | `off(event: string, listener): undefined` | A name and the exact same listener function | `undefined` | Removes that listener. See the identity note below: a distinct function object does not match. |
| `emit` | `emit(event: string, ...args): undefined` | An announcement name, then up to 8 values to hand along | `undefined` | Calls every listener registered for that name, in registration order. |
| `onAny` | `onAny(listener: (name: string, ...args) => undefined): undefined` | A function receiving the announcement name first | `undefined` | A wildcard: hears *every* announcement. Only legal on a board whose type map allows any name (index signature). |
| `offAny` | `offAny(listener): undefined` | The wildcard function | `undefined` | Unsigns a wildcard listener. |
| `isValidEventName` | `isValidEventName(name: string): boolean` | A name | `boolean` | Yes if that name is legal for this emitter (declared in its type map, or any name when the map allows any name). On the typed form, a yes answer also narrows the name for the checker in the guarded branch. |

For example, `bus.on("go", (a, b) => { … })` followed by `bus.emit("go", "x", 1)` calls the listener with `a = "x"` and `b = 1`.

The following behaviours apply:

- An announcement carries up to 8 values. A listener takes however many it declares: fewer is fine, and extra declared parameters simply receive `undefined`.
- Listeners are matched by function identity: two inline arrows are distinct listeners, so `off("go", () => { … })` never removes an earlier `on("go", () => { … })`. The function should be kept in a named variable where removal may be needed later.
- Payloads are not checked on the untyped form; listener parameters must be annotated explicitly where their types matter.

## Typed form: `EventEmitter<Events>`

With an interface map, the compiler checks every announcement at compile time:

```ts
interface Events {
  hello: (m: Msg) => undefined;
  logout: () => undefined;
}
const bus = new EventEmitter<Events>();
bus.on("hello", (m) => { /* m is a Msg — no annotation needed */ });
bus.emit("hello", { id: 1, text: "hi" });  // checked field by field
```

The rules are as follows:

- The announcement name must be one listed in the map — written directly, held in a variable with a literal type, or picked from a union of literals. A map may instead declare an index signature (`[name: string]: (m: Msg) => undefined`), which accepts any name.
- Listener parameters are inferred from the map; an explicit annotation must agree with the map, and a listener may not declare more parameters than the map provides.
- A made-up announcement name is rejected (`CP3305`); the wrong number of values is `CP3403`; values of the wrong kind are `CP3401`.
- Emitting with a *variable* name on a map with only concrete names is rejected (`CP3401`). Guard it first: `if (bus.isValidEventName(name)) { bus.emit(name, …) }` — the guard proves the name — or wrap the emit in `try`/`catch`.
- `onAny`/`offAny` need an index-signature map; on a concrete-only map they are rejected, since the wildcard could never lawfully fire.
- A payload written out by hand is checked field by field against the map.

## Related pages

- [Timers, events, and parallel](/language/99-global-builtins/03-timers-events-and-parallel.md) — the checked-board rules in full
- [Errors](/language/06-modules-and-errors/02-errors)
