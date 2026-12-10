---
title: "Retired type names: `any`, `void`, `unknown`"
---
There is no catch-all type in CP3, and the three spellings TypeScript developers expect are not available as annotations:

- `any` is rejected with diagnostic `CP3806`; use a concrete type, or `object` for an untyped value.
- `void` as an annotation spelling is rejected with `CP3420`; annotate returns as `undefined` (`function log(): undefined { ... }`). `Promise<undefined>` is the spelling for a promise that produces no useful value.
- `unknown` as an annotation spelling is rejected with `CP3421`; use a concrete type, or `object`.

An `object`-annotated binding stores whatever its initializer holds (a record, an object literal, a class instance). Member access on an `object` value is rejected (`CP3401`): `object` has no members, as in TypeScript. An `object` binding without an initializer is also rejected (`CP3401`). Where an API needs a validated value, supply a generic type argument such as `JSON.parse<Config>(text)`; the parse itself is checked by the API, not by bare typing.
