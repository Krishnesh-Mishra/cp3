---
title: "Function templates"
---

## Definition

A **function template** defines a family of C++ functions using parameters that stand for types or compile-time values. A supported template appears under one name in CP3.

```cpp
template<class T>
T add(T left, T right) { return left + right; }
```

```ts
const left: i32 = 20;
const right: i32 = 22;
const whole = sdk.add(left, right);
const fraction = sdk.add<f64>(1.25, 2.5);
const text = sdk.add("CP", "3");
console.log(whole, fraction, text); // 42 3.75 CP3
```

The first call supplies two `i32` arguments, so CP3 infers `T` from them. The second explicitly chooses `f64`. The last selects strings and uses addition to concatenate them. The native compiler must be able to see the template definition and compile the requested operation for the selected type.

## Several template parameters

```cpp
template<class T, class U>
T convert(U value) { return static_cast<T>(value); }

template<class T, unsigned Count>
T multiply(T value) { return static_cast<T>(value * Count); }
```

```ts
const value: i32 = 7;
const converted = sdk.convert<f64>(value);
const product = sdk.multiply<i32, 3>(value);
console.log(converted, product); // 7 21
```

In `convert`, the argument supplies `U`. The result type `T` appears only in the return type, so specify it explicitly. In `multiply`, the second template argument is an integer known at compile time. Use an integer literal within the declared C++ type's range. If a template depends on an unsupported C++ expression, an [adapter](../06-binding-authors/01-adapters.md) can expose the particular operation your application uses.

## Next step

[Writing a binding](../06-binding-authors/index.md) — Describe lifetime rules, diagnose failed calls and measure the cost of a wrapper.
