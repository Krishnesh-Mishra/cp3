---
title: "Type narrowing"
---
A value declared as a union may be used more precisely after a supported condition establishes which alternative is present. The supported guards include:

- `typeof x === "number"` / `"string"` / `"boolean"` (and the `!=` forms) for scalar unions;
- `x === undefined` / `x !== undefined` / `x === null` / `x !== null`;
- `if (x)` / `if (!x)` for a `boolean` value and for nullable narrowing;
- assignment narrowing: after `v = 4`, a later read of `v` is `number`;
- member, `this.x`, and nested-chain receivers (`if (node.next !== null) { node.next.value }`);
- `bus.isValidEventName(name)` for a typed `EventEmitter` (see [Global builtins](../../../99-global-builtins.md)).

The two arms of an `if` are merged like TypeScript merges them: after the `if`, the compiler sees the union of what the arms concluded, and an arm that returns, throws, breaks, or continues never reaches the merge point. An `if (!x)` guard narrows `x` to the falsy subset of its type (and the true branch to the truthy subset).

CP3 does not implement literal-tag discriminated-union narrowing (there is no implicit `x.kind === "a"` partition). A union of all-literal members of one string family spells itself as the base family at assignability sites. Check [control flow](../../../03-control-flow/01-conditions-and-loops/index.md) and the test corpus when relying on a specific guard.
