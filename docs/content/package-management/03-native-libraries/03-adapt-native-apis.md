---
title: Adapt pointers, handles, and callbacks
---

A header describes the types in a call. The library's documentation tells you how to use the values and how long they are valid. A pointer may refer to one value, a buffer, or a library object you must close. Check those rules when you design the CP3 API for your package. Some SDK calls can be exposed directly, while others need a small adapter function.

## Make a pointer result into a value

Suppose a C library writes a count into a caller-provided integer.

```c
void job_count(int *out);
```

A `void` function whose last parameter is a writable scalar pointer named `out` or beginning with `out_` is exposed as a function returning that scalar. For an `int` status where zero means success, annotate the function with `@cp3 scalar_output_zero_success` to have the binding check the status before returning the value.

```ts
import native "jobs" as jobs;

const count: i32 = jobs.job_count();
```

For example, `void measure(double *out_value)` becomes a call returning an `f64`. For a function that writes multiple outputs, provide an adapter for the result your package needs.

If a `void` function writes several numeric or boolean outputs through writable parameters named `out_*`, the binding returns an object. The fields use the names after `out_`. The remaining inputs keep their C declaration order.

```c
void measure(int input, int *out_low, double *out_high);
```

```ts
const range = sdk.measure(10);
console.log(range.low, range.high);
```

The same object form works with `@cp3 scalar_output_zero_success` on an `int`-returning function. A nonzero status throws before any outputs reach CP3.

## Pass a plain struct

For a named C struct with public scalar fields, create a value from a literal using the generated name.

```ts
const point = geometry.Point({ x: 1.0, y: 2.0 });
geometry.move(point, 10.0, 20.0);
const x = point.x;
```

CP3 stores a real C `Point`. If `move` receives a `Point*`, it works on the same storage that CP3 reads. A call taking `Point` by value receives a separate C value. Keep the CP3 owner alive for as long as C uses its address. When the header is usable from C++, supported records can also have packed scalar fields and named scalar bit-fields. The native compiler applies the layout from the header.

### Read embedded fields

A supported C struct can contain another named struct, a fixed-size array of scalars, or a numeric pointer. The imported object lets you reach those fields by name.

```ts
const image = sdk.load_image();
console.log(image.width, image.height);

const pixels = image.data.asArray(image.size);
const first: u8 = 255;
pixels[0] = first;
```

An embedded struct or fixed array aliases the parent record. A fixed array has `.length`, and CP3 checks its indexes. Supply a normal CP3 array with exactly the declared number of elements when constructing a record that contains a fixed array. A numeric pointer field follows the same length rules as a returned native pointer. If the SDK allocates the pointed-to pixels separately, they remain subject to the SDK's lifetime rules.

## Work with an object returned by C++

If a native class exposes a supported public constructor, call the class through the import alias. Call a supported static method through the class name. A trailing C++ default can be omitted from a native call, including a constructor or method call.

```ts
const first = sdk.Value();
const second = sdk.Value.twice(10);
console.log(first.increment(), second.read());
```

When a C++ function, constructor, or method has multiple signatures, CP3 selects a supported signature from the argument count and types. Use explicitly typed arguments if a literal fits several signatures.

An SDK can return a class through `std::shared_ptr<T>` or `std::unique_ptr<T>`. CP3 retains the returned ownership, and the object's lifetime then follows the aliases and any shared ownership retained by the SDK. You can pass an owned object to a compatible shared-pointer parameter.

An SDK can also return a class pointer or a C++ lvalue reference. CP3 exposes the borrowed object and its supported methods. A const reference or pointer only exposes const methods. The SDK controls the borrowed object's lifetime, so keep its owner alive for as long as the borrowed value is in use.

When a binding exposes a return type from a C++ class, keep the returned value in a CP3 variable and call the methods listed in the binding. For example, these SDK declarations provide a `Value` that can be read, changed, and passed to another SDK function.

```cpp
class Value {
public:
    ~Value();
    int read() const;
    void write(int amount);
};

Value make_value(int amount);
int read_value(const Value& value);
```

```ts
import native "demo" as sdk;

const value = sdk.make_value(12);
value.write(30);
const amount: i32 = sdk.read_value(value);
```

CP3 manages the lifetime of the returned object. This form applies to complete classes that can be destroyed from outside the class. Use public, non-overloaded instance methods and pass the object to functions that accept its type. Passing by value still requires the copy operation the C++ declaration calls for. Borrowed C++ reference results, constructors, and static methods need an adapter. A C handle with an explicit close function follows the SDK's own release rules, described in the next section.

Some C++ APIs accept a parameter type that the SDK can construct from the object you already have. For example, if `Input` has a public implicit constructor from `const Value&`, an imported `read_input(const Input&)` can accept `sdk.read_input(value)` directly. This conversion applies when the parameter takes `Input` by value or by const reference. Check the generated signature for the accepted input types.

If an imported C++ call throws a standard C++ exception, use `try` and `catch` to handle it. SDK calls that report failure through a status value still follow the SDK's status rules.

```ts
import console from "std/console";

try {
  sdk.may_fail(-1);
} catch (error) {
  console.log(error.message);
}
```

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

### View a returned numeric pointer

A single numeric pointer parameter without an accompanying length can receive a scalar of the corresponding type. CP3 provides C with storage for that value. The SDK may use the temporary for the call, and a returned native pointer view retains the temporary when necessary. The source scalar itself remains independent. Pass `null` when an SDK accepts an absent pointer.

```ts
const port: i32 = 3000;
console.log(sdk.read_port(port));
const squared = sdk.square(12);
console.log(squared[0]);
```

Some libraries return an address into storage they own. CP3 can read and write the elements at that address while the library keeps the storage live. A pointer to `const` elements allows reads only.

```c
int *samples(void);
size_t sample_count(void);

/** @cp3 pointer_length */
const int *default_samples(size_t *count);
```

```ts
const data = sdk.samples();
data[0] = 42;

const view = data.asArray(sdk.sample_count());
console.log(view.length, view[0]);

const defaults = sdk.default_samples();
console.log(defaults.length, defaults[0]);
```

`data[0]` uses the C pointer directly, so the caller must ensure the index is valid. Reading `data.length` produces a compile-time error because the length is unknown. `asArray(count)` creates a zero-copy view with a checked element count. You can also use it to shorten a view whose length is already known.

Use `.offset(count)` to move the view forward by an element count. If the view has a known length, the result has the remaining length and CP3 checks that the offset is within the original view.

When an SDK returns an opaque address or another numeric pointer, `.cast<T>()` interprets it as a pointer to `T`. The cast preserves read-only access and checks alignment. Supply the element count again with `.asArray(count)` because the original count may describe a different element size.

```ts
const values = sdk.get_address().cast<i32>().asArray(4);
values[0] = 10;
sdk.update_values(values);
```

The developer must know the actual native allocation and its element type when casting. A bounded view of the matching element type can also be supplied to a function that accepts a pointer and element count. The call uses the view's existing address and length. For an SDK that returns a pointer to another pointer, index once to obtain the inner pointer, then apply its own length rules.

Use `@cp3 pointer_length` in the bound header when the last native parameter writes the element count. The CP3 call omits that parameter and returns a view with `.length` and checked indexing. The SDK still controls the lifetime of the storage. Use or release the pointer according to the SDK's rules, and finish with the view before any call that frees or invalidates it.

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

Start with [Choose a callback lifetime](./12-callback-contracts.md). With an unannotated callback parameter, save the [registration](./15-manual-registration.md) and call `.release()` once C has finished with it. A binding author can also [pair two SDK calls](./14-callback-pairs.md) to manage that lifetime.

In this C declaration, `handler` is a function pointer. The C library can invoke it during the current call or store it to invoke later, according to its API.

```c
void on_event(void (*handler)(int code, void *context), void *context);
```

For a function that invokes callbacks on the calling thread before returning, mark that contract in the header being bound. For a third-party SDK, put the annotated declaration in an adapter header.

```c
/** @cp3 synchronous_callback */
int apply(int value, int (*fn)(int));
```

```ts
const input: i32 = 3;
const factor: i32 = 2;
const result = sdk.apply(input, x => x * factor);
```

The binding keeps the CP3 functions alive for the call and rethrows a callback error after C returns. Each callback can take supported scalars, strings, handles, or numeric pointers and return a supported scalar, handle, or `void`. Each thread supports up to 32 active callbacks of the same signature, including callbacks in nested calls. Use this feature only when the library calls each callback on the calling thread and finishes using it before returning. Any borrowed pointer passed into the callback follows the SDK's lifetime rules.

For a callback that needs explicit dispatch, use `@cp3 queued_callback` followed by the exact C name of the unregister function. The callback takes scalar or C string arguments followed by its `void *` context and returns `void`. String payloads are copied when C calls the callback, so the original text can expire before CP3 dispatches the event. Unregister must prevent future invocations and wait for any native calls already in progress.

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

If the library exposes a socket and progress API, a CP3 loop can wait with [std/io](./04-async-native-io/index.md). If reading events blocks, put the blocking read on a [worker](./05-blocking-libraries-and-workers.md). Callbacks passed to `io.pollUntilDone()` or `thread.on()` are invoked by the CP3 runtime.

### Call a function pointer supplied by the SDK

When a native function returns a supported function pointer, or an SDK record exposes one as a field, call it with normal function syntax. A null function pointer throws if called. Function-pointer fields are read-only in CP3.

```ts
const operations = sdk.get_operations();
console.log(operations.increment(10));

const increment = sdk.get_increment();
console.log(increment(10));
```

These signatures can take supported scalars, enums, strings, and native pointers. Their supported return values include scalars, enums, strings, pointers, and `void`. The SDK is responsible for keeping the native function callable during use. The original C or C++ declaration is available from editor hover when the binding includes it.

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

CP3 supplies the output slot, checks the enum returned by C, then reads only the selected field. A tag outside the binding's known cases raises an error. `typeof` reports the exact alternative name — `"i32"` or `"f64"` here — so callers branch on the width with `typeof value === "i32"`.

### Access an untagged C union

For an untagged union with supported scalar fields, use the field named by the SDK's contract. Writing a field sets the active member. The fields share storage, so after writing `decimal`, read `decimal` until the SDK or your code sets another member. Initialize a new union with exactly one field.

```ts
const value = sdk.get_value();
console.log(value.integer); // The SDK returned the integer member.
value.decimal = 1.5;
console.log(value.decimal);

const other = sdk.Value({ decimal: 2.5 });
```

## Use globals, macros, and templates

An externally linked scalar such as `extern int debug_level;` is exposed as a live property. For a const declaration, the compiler rejects writes.

```ts
const before: i32 = sdk.debugLevel;
sdk.debugLevel = 2;
```

A two-argument macro of the form `#define ADD(a, b) ((a) + (b))` is available as `sdk.ADD`. CP3 evaluates each argument once before invoking the macro. Read-only constants keep their original names, so `#define VERSION "1.0"` is `sdk.VERSION`. See [Macros and constants](./06-macros-and-constants.md) for inference, evaluation order, forwarding and unsupported forms.

A C++ function template such as `template<class T> T add(T a, T b) { return a + b; }` has one public name. The arguments and result use the same type parameter. Use `sdk.add<i32>(2, 3)` to choose a mapped type, or supply arguments from which CP3 can infer it. The template definition must be available to the C++ compiler, and that compiler checks whether the specialization works for the chosen type.

Supported native function templates can also take several type parameters and integral template parameters. For a template declared as `template<class T, unsigned Count> T multiply(T value)`, supply the compile-time count as a literal type argument.

```ts
const result = sdk.multiply<i32, 3>(7);
```

Type parameters that appear directly in value arguments can be inferred. Supply an explicit type when inference has no matching argument. Integral template values must be explicit literals within the declared C++ type's range.

## Call functions with `...`

CP3 passes the extra arguments as ordinary arguments. A C function declared with `...` receives C's default promotions, for example `f32` becomes `double` and `i8` becomes `int`.

```ts
const value: i32 = 42;
sdk.printf("value = %d\n", value);
```

Supply the extra arguments in the order and types specified by the SDK. For `printf`, the format string determines those types. The binding checks whether a value can be passed through `...`.

## Pass a list of typed arguments

Some SDK functions accept a `void **` argument list. The SDK's documentation tells you the order and exact type of each entry. For example, suppose `check_args` reads an `int` followed by a `float`.

```c
int check_args(void **args);
```

Enable the conversion when installing the binding. Use the exact function and parameter names from the header.

```sh
cp3c native-install ./sdk/include/demo.h --name demo --lib-dir ./sdk/lib --link demo --pointer-args check_args:args
```

Pass the list directly in the call. Use typed CP3 values for scalar arguments, and match the order in the SDK's example. Supported imported enum and handle values can also be entries.

```ts
import native "demo" as sdk;

const count: i32 = 128;
const scale: f32 = 0.5;
const status = sdk.check_args([count, scale]);
```

Use `null` for an absent list if the SDK accepts it. Use this option for an argument list that the SDK uses only during the call. Changes to those argument values in native code do not update the original CP3 variables. CP3 checks the kinds of values it can pass, and the SDK contract still determines which kinds and how many values a particular call requires.

## Adapt API shapes the binder skips

| SDK surface | Wrapper approach |
| --- | --- |
| Retained buffer without a compatible unregister function | Own the storage in native code until the library releases it, then expose the data through a supported interface. |
| Flexible array members with unsupported element types | Use the SDK's allocation and copy functions through an opaque handle. |
| Variadic arguments needing custom conversion | Provide a fixed function for the argument types your package uses. |
| Other macros, globals, templates, or C++ methods | Expose the operation as a free function with supported parameter and result types. |

Document the wrapper's ownership, status, and thread rules in the package's public API. Consumers need the rules that affect how they use the package, such as when to close a connection or whether they can call an operation concurrently.
