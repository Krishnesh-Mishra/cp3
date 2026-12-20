---
title: "Strings and containers"
---

## Strings

Supported `std::string` values and read-only `const std::string&` inputs use a CP3 `string`. Check the SDK's encoding rules when text originates on another system.

```cpp
std::string label(const std::string& name);
```

```ts
const title = sdk.label("north");
```

## Vectors

A C++ `std::vector<T>` has a variable number of elements. For supported scalar and string element types, pass a CP3 array to an input taken by value or by const reference.

```cpp
std::vector<int> numbers(int first);
int vector_sum(const std::vector<int>& values);
```

```ts
const values = sdk.numbers(5);
console.log(values.length, sdk.vector_sum(values)); // 2 11
values[0] = 8;
console.log(sdk.vector_sum(values));                // 14
```

Here `numbers(5)` returns 5 and 6. The returned container becomes an independent CP3 array. The second call to `vector_sum` sees the changed first element because it receives the array again.

## Fixed arrays

```cpp
std::array<double, 2> pair_values();
double pair_sum(std::array<double, 2> pair);
```

```ts
const pair = sdk.pair_values();
console.log(pair.length, sdk.pair_sum(pair));
```

The length of a `std::array` is part of its C++ type. The CP3 array can grow, but `pair_sum` accepts exactly two elements. Appending a third value and passing the whole array raises a length error.

## Next step

[Function templates](./04-templates.md) — Infer a type from an argument or select it explicitly.
