---
title: "`for...in` over collections"
---
`for...in` walks the runtime key set of a collection, not the static shape of an object:

- an array yields its indices as `number`;
- a `Map` yields its keys (in insertion order);
- a `Set` yields its insertion indices as `number`;
- a plain object or a class instance is rejected (`CP3805`) because its key set is known at compile time — access fields by name, or use `Map<K, V>` when the keys are dynamic.

```ts
for (const index in [10, 20, 30]) {
  console.log(index); // 0, 1, 2 — each is a number
}
```
