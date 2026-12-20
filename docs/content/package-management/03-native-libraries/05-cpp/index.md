---
title: "C++ libraries"
---

## A value returned by a library

A C++ **class** defines a type together with operations that its instances provide. These operations are called **methods**. The following SDK returns an object whose methods read and change an integer.

```cpp
class Value {
public:
    `Value();
    int read() const;
    void write(int amount);
};

Value make_value(int amount);
int read_value(const Value& value);
```

```ts
const value = sdk.make_value(12);
const alias = value;
alias.write(30);
console.log(value.read());          // 30
console.log(sdk.read_value(value)); // 30
```

`make_value` returns a complete value. CP3 manages its lifetime. Both variables refer to that one object, so a call through `alias` changes the value seen through `value`. The `const` after `read()` means the method can run on a read-only object.

Check the installed binding for the constructors, methods and functions available for each class. The native compiler needs the class definition and an accessible destructor to manage an owned value. A library may also expose a pointer or a reference to an object it owns.

## Contents of this section

1. [Constructors and methods](./01-constructors-and-methods.md) — Create objects, select an overload and handle an exception.
2. [Owned and borrowed objects](./02-ownership.md) — Determine which object must remain available while using a reference.
3. [Strings and containers](./03-sequences.md) — Pass strings and arrays and check fixed container sizes.
4. [Function templates](./04-templates.md) — Infer a type from an argument or select it explicitly.
