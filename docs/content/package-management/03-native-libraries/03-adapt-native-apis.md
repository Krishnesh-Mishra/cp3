---
title: Adapt pointers, handles, and callbacks
---

A header describes the types in a call. The library's documentation describes what those values mean and how long they are valid. A pointer may be one value, a buffer, an object the caller must release, or an object the library owns. A CP3 package can put the necessary adaptation in a native wrapper and expose ordinary functions to consumers.

## Make a pointer result into a value

Suppose a C library writes a count into a caller-provided integer.

```c
void job_count(int *out);
```

A `void` function whose last parameter is a writable scalar pointer named `out` or beginning with `out_` is exposed as a function returning that scalar. CP3 supplies a slot of the original C type and reads the result when the call returns. For an `int` status where zero means success, annotate the function with `@cp3 scalar_output_zero_success`. CP3 checks the status before using the output.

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

For example, `void measure(double *out_value)` becomes a call returning an `f64`. For a function that writes multiple outputs, provide an adapter for the result your package needs.

## Pass a plain struct

For a named C struct with public scalar fields, create a value from a literal using the generated name.

```ts
const point = geometry.Point({ x: 1.0, y: 2.0 });
geometry.move(point, 10.0, 20.0);
const x = point.x;
```

CP3 stores a real C `Point`. If `move` receives a `Point*`, it works on the same storage that CP3 reads. A call taking `Point` by value receives a separate C value. Keep the CP3 owner alive for as long as C uses its address. When the header is usable from C++, supported records can also have packed scalar fields and named scalar bit-fields. The native compiler applies the layout from the header.

## Manage a native connection or buffer

Suppose a library exposes `Db* db_open(const char*)` and `void db_close(Db*)`. The binder can carry the pointer as a typed opaque handle. A free function in the same binding whose first argument accepts that handle can also be called as a method.

```ts
const conn = db.open(url);
if (!conn.isNull()) {
  conn.close();
}
```

In this example the binding shortens the shared `db_` prefix. The original C function names are still callable on the import. Closing is explicit. Follow the SDK's ownership rules and stop using all aliases after closing the handle.

For a writable, final handle output such as `Db **out`, use `@cp3 handle_output_zero_success` when the function returns an `int` status and zero means success. Use `@cp3 handle_output_void` when the function returns `void`. CP3 supplies the pointer slot and returns its value. It starts null so a documented no-result path can be checked with `isNull()`.

### Copy bytes returned by a library

Use `@cp3 copy_buffer` when a function returns a borrowed byte address and writes its length to a final `size_t*` parameter. The bytes must remain readable immediately after the function returns. CP3 copies them into a new `Buffer` before returning to the caller.

```c
/** @cp3 copy_buffer */
const unsigned char *image_pixels(Image *image, size_t *length);
```

```ts
const pixels = sdk.image_pixels(image);
sdk.image_close(image);
console.log(pixels.length);
```

The library still owns the source allocation. For allocations that must be freed by the caller, use an adapter that follows the library's release rule.

### Borrow a buffer through a C record

Use `@cp3 buffer_record` on a function that borrows a C struct pointer for the duration of the call. The struct must have a byte pointer named `data`, a `size_t size` field, and supported scalar fields. Pass an inline CP3 object literal containing a `Buffer` for `data` and values for the other fields. The binding fills the C struct and derives `size` from the supplied view.

```c
/**
 * @cp3 buffer_record
 * @cp3 copy_buffer
 */
const unsigned char *image_crop(const Image *image, size_t *length);
```

```ts
const cropped = sdk.image_crop({ data: pixels, width: 32, height: 32 });
```

The C record lives through the call and any immediate result copy. C must finish with the record and its data address by then.

### Keep a buffer registered with C

Pair `@cp3 retain_buffer group_name` on a `void` function accepting a byte pointer and length with `@cp3 release_buffer group_name` on a matching `void` function accepting the byte pointer alone. The lengths describe bytes. The declaration names and calling pattern follow the SDK.

```ts
const window = bytes.subarray(0, 128);
sdk.register_bytes(window);
sdk.write_samples();
sdk.unregister_bytes(window);
```

CP3 keeps the backing storage alive from registration until unregister returns. Pass the same view address to unregister and follow the SDK's synchronization rules while it can access the bytes. The unregister call must wait for outstanding native uses to stop. Keep a reachable view so you can unregister it.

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

For a callback that the library retains or invokes on another thread, use `@cp3 queued_callback` followed by the exact C name of the unregister function. The callback takes scalar arguments followed by its `void *` context and returns `void`. Unregister must prevent future invocations and wait for any native calls already in progress.

```c
/** @cp3 queued_callback stop_events */
void start_events(void (*handler)(int code, void *context), void *context);
void stop_events(void *context);
```

```ts
import native "events" as events;

const subscription = events.start_events((code: i32): undefined => {
  console.log(code);
});
subscription.dispatch();
subscription.close();
```

Native threads enqueue values, and `dispatch()` runs the listener on the CP3 thread that registered it. It returns the number of calls delivered. Call it whenever your application is ready to process events, then call `close()` on that same thread. The queue holds up to 1,024 pending events. Dispatch reports overflow or a listener error, and close discards pending events. A library that needs a synchronous decision from a foreign thread needs a native adapter.

If the library exposes a socket and progress API, a CP3 loop can wait with [std/io](./04-socket-readiness.md). If reading events blocks, put the blocking read on a [worker](./05-blocking-libraries-and-workers.md). Callbacks passed to `io.pollUntilDone()` or `thread.on()` are invoked by the CP3 runtime.

## Return a tagged C union

Mark an enum-returning function whose last C argument writes a union. It can have two or more supported numeric or boolean alternatives, each with a distinct mapped CP3 type. Name the enum cases after the fields, optionally with an underscore-delimited prefix.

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

A two-argument macro of the form `#define ADD(a, b) ((a) + (b))` can be imported as `sdk.add`. CP3 evaluates each argument once before invoking the macro. Supported scalar expressions can also use numeric literals, arithmetic, comparisons, logical operators, and conditional expressions. Macros that expand into statements or declarations, call other functions, or use token pasting need an adapter.

A C++ function template such as `template<class T> T add(T a, T b) { return a + b; }` has one public name. The arguments and result use the same type parameter. Use `sdk.add<i32>(2, 3)` to choose a mapped type, or supply arguments from which CP3 can infer it. The template definition must be available to the C++ compiler, and that compiler checks whether the specialization works for the chosen type.

## Call functions with `...`

CP3 passes the extra arguments as ordinary arguments. A C function declared with `...` receives C's default promotions, for example `f32` becomes `double` and `i8` becomes `int`.

```ts
const value: i32 = 42;
sdk.printf("value = %d\n", value);
```

Supply the extra arguments in the order and types specified by the SDK. For `printf`, the format string determines those types. The binding checks whether a value can be passed through `...`.

## Adapt API shapes the binder skips

| SDK surface | Wrapper approach |
| --- | --- |
| Retained buffer without a compatible unregister function | Own the storage in native code until the library releases it, then expose the data through a supported interface. |
| Untagged unions and flexible array members | Use the SDK's rules to select the union field. For a flexible array, use the SDK's allocation and copy functions through an opaque handle. |
| Variadic arguments needing custom conversion | Provide a fixed function for the argument types your package uses. |
| Other macros, globals, templates, or C++ methods | Expose the operation as a free function with supported parameter and result types. |

Document the wrapper's ownership, status, and thread rules in the package's public API. Consumers need the rules that affect how they use the package, such as when to close a connection or whether they can call an operation concurrently.
