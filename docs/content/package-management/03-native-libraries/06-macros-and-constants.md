---
title: Macros and constants
---

Use the spelling from the SDK header, including capital letters. A macro can name a constant or describe an expression. A constant becomes a read-only property. An expression with parameters uses ordinary CP3 call syntax.

```c
#define VERSION "1.0"
#define FAILURE (-1)
#define LOW_BYTE(x) ((x) & 0xffu)
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define TWICE(x) ((x) + (x))
```

```ts
import native "demo" as sdk;
import console from "std/console";

console.log(sdk.VERSION, sdk.FAILURE);
console.log(sdk.LOW_BYTE<u32>(511)); // 255
console.log(sdk.MAX<i32>(3, 8));     // 8
console.log(sdk.TWICE("go"));        // gogo
```

## Choose the argument type

Use a type argument when the SDK expects a particular integer width. Otherwise CP3 infers a common type from the arguments. Bitwise expressions require native integers. Expressions that use only addition of parameters also accept strings.

Each argument is evaluated once, in order. If the header uses a parameter twice, both uses receive the same value.

```ts
let i: i32 = 3;
const value = sdk.TWICE(i++);
console.log(value, i); // 6 4
```

## Follow a function alias

An SDK can provide a shorter name for a function. A direct alias or a macro forwarding the same parameters in order can use the target function's signature.

```c
int increment(int value);
#define NEXT(x) increment((x))
#define ADVANCE increment
```

```ts
console.log(sdk.NEXT(7), sdk.ADVANCE(8)); // 8 9
```

The target function must be available to the binding. For macros that generate declarations, paste tokens, rearrange arguments or execute statements, expose a small typed C function in an adapter header. Run native-install again after changing the header.

Older packages can continue using an unambiguous lowercase macro alias. Prefer the header spelling in new code, especially when an SDK has a function with a similar lowercase name.
