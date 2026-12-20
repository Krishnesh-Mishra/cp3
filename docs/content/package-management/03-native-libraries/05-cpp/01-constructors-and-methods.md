---
title: "Constructors and methods"
---

## Constructing an object

A **constructor** creates an instance of a class. A **static method** belongs to the class and can be called before you have an instance.

```cpp
class Value {
public:
    explicit Value(int contents = 11);
    int read() const;
    int increment(int amount = 2);
    static Value twice(int contents = 9);
};
```

```ts
const first = sdk.Value();
const second = sdk.Value.twice(10);
console.log(first.read(), second.read()); // 11 20
console.log(first.increment());           // 13
console.log(first.increment(3));          // 16
```

In this example the constructor initializes the value to its argument and `twice` creates a value with twice its argument. The trailing defaults in the declaration explain why `Value()` and `increment()` are valid calls. A declared trailing default also works for a supported free function.

## Overloads

An **overload** is one of several declarations with the same name and different parameter lists. CP3 uses the argument count and types to select a supported declaration.

```cpp
int choose(int value);
double choose(double value);
```

```ts
const whole: i32 = 3;
const fraction: f64 = 2.5;
const a = sdk.choose(whole);
const b = sdk.choose(fraction);
```

The first call selects the integer form. The second selects the floating-point form. Use explicitly typed arguments when a literal would leave more than one possible choice.

## An input conversion

A library may provide a public constructor such as `Input(const Value& value)` for conversion to a temporary input object. When the generated signature lists that conversion, a function taking `Input` by value or by const reference can receive `sdk.read_input(value)` directly. Keep the source available for the duration of the call. Passing an object by value still requires any copy the native declaration calls for.

## Exceptions

```ts
try {
  sdk.may_fail(-1);
} catch (error) {
  console.log(error.message);
}
```

A standard C++ exception from an imported call can be caught in CP3. A library that reports a status code requires a separate status check even when the call completes normally.

## Next step

[Owned and borrowed objects](./02-ownership.md) — Determine which object must remain available while using a reference.
