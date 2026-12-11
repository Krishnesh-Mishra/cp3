---
title: Adapt pointers, handles, and callbacks
---

A header describes the types in a call. The library's documentation describes what those values mean and how long they are valid. A pointer may be one value, a buffer, an object the caller must release, or an object the library owns. A CP3 package can put the necessary adaptation in a native wrapper and expose ordinary functions to consumers.

## Make a pointer result into a value

Suppose a C library writes a count into a caller-provided integer.

```c
void job_count(int *out);
```

A `void` function whose last parameter is a writable `int*` named `out` or beginning with `out_` is exposed as an `i32`-returning function. CP3 supplies an integer slot and reads the result when the call returns. Use it for C APIs that write one integer during the call. An adapter still helps when the C signature has a different shape or returns a status code.

```cpp
#pragma once
#include "job_sdk.h"

namespace jobs {
inline int count() {
    int value = 0;
    job_count(&value);
    return value;
}
}
```

```ts
import native "jobs" as jobs;

const count: i32 = jobs.count();
```

The same approach can hide an output pointer and a status code. The adapter checks the status before using the output. For a C struct, an adapter can construct the actual C value from scalars, call the library, and expose the fields it needs as supported results.

## Pass a plain struct

For a named C struct with public scalar fields, create a value from a literal using the generated name.

```ts
const point = geometry.Point({ x: 1.0, y: 2.0 });
geometry.move(point, 10.0, 20.0);
const x = point.x;
```

CP3 stores a real C `Point`. If `move` receives a `Point*`, it works on the same storage that CP3 reads. A call taking `Point` by value receives a separate C value. Keep the CP3 owner alive for as long as C uses its address.

## Manage a native connection or buffer

Suppose a library exposes `Db* db_open(const char*)` and `void db_close(Db*)`. The binder can carry the pointer as a typed opaque handle. A free function in the same binding whose first argument accepts that handle can also be called as a method.

```ts
const conn = db.open(url);
if (!conn.isNull()) {
  conn.close();
}
```

In this example the binding shortens the shared `db_` prefix. The original C function names are still callable on the import. Closing is explicit. Follow the SDK's ownership rules and stop using all aliases after closing the handle.

For a library that returns memory, inspect whether the caller owns it, which release function it requires, and whether the next call can invalidate it. Read or copy the data while it remains valid. Close each owned resource once. A borrowed value follows the library's lifetime rule. A buffer used after the initiating call needs an owner that stays alive until the library has finished with it.

## Understand which side calls a callback

In this C declaration, `handler` is a function pointer. The C library can invoke it during the current call or store it to invoke later, according to its API.

```c
void on_event(void (*handler)(int code, void *context), void *context);
```

For a function that invokes one callback on the calling thread before returning, mark that contract in the header being bound. For a third-party SDK, put the annotated declaration in an adapter header.

```c
/** @cp3 synchronous_callback */
int apply(int value, int (*fn)(int));
```

```ts
const input: i32 = 3;
const factor: i32 = 2;
const result = sdk.apply(input, x => x * factor);
```

The binding keeps the CP3 function alive for the call and rethrows a callback error after C returns. The callback can take and return supported scalars, or return `void`. The pointer belongs to that call and thread. Calls cannot nest a second active bridge of the same signature on that thread. Use this feature only when the library promises that it never saves the callback, uses it on another thread, or invokes it after returning.

For retained or cross-thread callbacks, a native handler can enqueue events for CP3 to receive later. Check the library's threading and unregister rules before releasing the queue. If the library exposes a socket and progress API, a CP3 loop can wait with [std/io](./04-socket-readiness.md). If reading events blocks, put the blocking read on a [worker](./05-blocking-libraries-and-workers.md).

For example, if the adapter exports `int next_event(void)` and documents `-1` as an empty queue, the package can use an ordinary CP3 callback.

```ts
import native "events" as events;

function dispatchNext(listener: (code: i32) => void): void {
  const code: i32 = events.next_event();
  if (code !== -1) listener(code);
}
```

Callbacks passed to `io.pollUntilDone()` or `thread.on()` are invoked by the CP3 runtime and need no native callback bridge.

## Return a tagged C union

Mark an enum-returning function whose last C argument writes a union. This form supports one C `int` field and one `double` field. Name the enum cases after the fields, optionally with an underscore-delimited prefix.

```c
union Value { int i32; double f64; };
enum ValueKind { VALUE_I32, VALUE_F64 };

/** @cp3 tagged_union */
enum ValueKind read_value(union Value *out);
```

```ts
const value: i32 | f64 = sdk.read_value();
```

CP3 supplies the output slot, checks the enum returned by C, then reads only the selected field. A tag outside the binding's known cases raises an error. JavaScript-style `typeof` reports both alternatives as `"number"`. If callers need to branch on the exact width, expose an explicit kind in the package API.

## Use globals, macros, and templates

An externally linked scalar such as `extern int debug_level;` is exposed as a live property. For a const declaration, the compiler rejects writes.

```ts
const before: i32 = sdk.debugLevel;
sdk.debugLevel = 2;
```

A two-argument macro of the form `#define ADD(a, b) ((a) + (b))` can be imported as `sdk.add`. CP3 evaluates each argument once before invoking the macro. The supported form also accepts subtraction, multiplication, and division on numbers. It excludes macros that expand into statements or declarations, evaluate an argument several times, or use token pasting.

A C++ function template such as `template<class T> T add(T a, T b) { return a + b; }` has one public name. The arguments and result use the same type parameter. Use `sdk.add<i32>(2, 3)` to choose a mapped type, or supply arguments from which CP3 can infer it. The template definition must be available to the C++ compiler, and that compiler checks whether the specialization works for the chosen type.

## Adapt API shapes the binder skips

| SDK surface | Wrapper approach |
| --- | --- |
| Retained output buffer | Own the writable storage in native code until the library releases it, then expose the data through a supported interface. |
| Other unions or flexible arrays | Use the SDK's tag and length to expose the field or byte range the caller needs. |
| Variadic call | Provide a fixed function for the argument types your package uses. |
| Other macros, globals, templates, or C++ methods | Expose the operation as a free function with supported parameter and result types. |

Document the wrapper's ownership, status, and thread rules in the package's public API. Consumers need the rules that affect how they use the package, such as when to close a connection or whether they can call an operation concurrently.
