---
title: "Owned and borrowed objects"
---

## Owning a returned value

C++ can return an object by value or transfer ownership through a **smart pointer**. A smart pointer is an object responsible for keeping another object alive.

```cpp
std::unique_ptr<Value> unique_value(int initial);
std::shared_ptr<Value> shared_value(int initial);
void retain_value(const std::shared_ptr<Value>& value);
void release_value();
```

```ts
const owned = sdk.unique_value(10);
const shared = sdk.shared_value(20);
sdk.retain_value(shared);
try {
  console.log(owned.read(), shared.read());
} finally {
  sdk.release_value();
}
```

A `unique_ptr` carries one native owner's responsibility. CP3 aliases access the same returned object. With `shared_ptr`, several owners can keep it available. In the example the SDK saves an additional reference through `retain_value`. Its matching `release_value` drops that reference. A compatible shared-pointer parameter can receive the shared object directly.

## Borrowing an object

```cpp
Value *borrow_value(Value& owner);
Value& reference_value(Value& owner);
const Value& readonly_value(const Value& owner);
```

```ts
const owned = sdk.unique_value(10);
const borrowed = sdk.borrow_value(owned);
if (!borrowed.isNull()) borrowed.write(45);

const reference = sdk.reference_value(owned);
reference.increment(5);
const view = sdk.readonly_value(owned);
console.log(view.read()); // 50
```

Here all three functions return access to the same object. The pointer result may be null. The reference returned by `readonly_value` allows only const methods, so `view.write(3)` is a compile-time error.

The SDK defines how long a borrowed result remains valid. Keep its owner available and avoid operations that replace or release the object during the borrow. An explicitly managed [C handle](../02-native-data/04-handles/01-open-and-close.md) follows the release rules of the C function that created it.

## Next step

[Strings and containers](./03-sequences.md) — Pass strings and arrays and check fixed container sizes.
