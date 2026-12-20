---
title: "Status and output handles"
---

## An output alongside the status

Many SDKs report success through the return value and write a resource into another parameter.

```c
enum DeviceStatus { DeviceSuccess = 0, DeviceFailure = 1 };
enum DeviceStatus device_allocate(void **devPtr, size_t size);
int device_read(void *handle);
```

Tell the installer which argument receives the output. It can appear before or after the regular inputs.

```sh
cp3c native-install device.h --name device --link device --handle-output device_allocate:devPtr
```

```ts
import native "device" as sdk;

const allocation = sdk.device_allocate(1024);
if (allocation.status === sdk.DeviceStatus.DeviceSuccess) {
  const device = allocation.devPtr;
  const reading = sdk.device_read(device);
}
```

In this example the SDK owns the device for the duration of the program. Here `devPtr` is a field containing an opaque handle. Pass it to the library that created it. A device address can identify memory that the CPU cannot read. Use the SDK's transfer functions to read or write device memory and its deallocation function when finished.

## Select outputs in a header

A package author can put the same information into a public adapter header. A text output becomes a string.

```c
/** @cp3 handle_output_status name */
int device_name(int index, const char **name);
```

```ts
const response = sdk.device_name(0);
if (response.status === 0) {
    console.log(response.name);
}
```

Repeat the command-line option for additional output parameters. Use only genuine writable output slots. A `void **` argument can also mean a list of input addresses. In that case see [typed arguments](../../01-install-and-call/06-argument-lists.md#typed-argument-lists).

## Several named outputs

Use `--handle-output function:parameter` for each output when the function returns an integer or enum status, or when it returns `void`. In addition to handles and text, the option accepts supported writable scalar outputs, including booleans, and output slots for native function pointers.

```c
/** @cp3 handle_output_status op */
void get_op(int (**op)(int));
```

```ts
const entry = sdk.get_op();
console.log(entry.op(4));
```

Here C writes a function pointer into the output slot. The result record has a field named `op`. There is no `status` property because the function returns `void`. For integer or enum results, check `status` before reading any accompanying fields.

Without the output annotation or command-line option, use a compatible slot supplied by the SDK, or `null` if the SDK explicitly permits an absent destination. For a slot containing text or a function pointer, `slot[0]` reads the current entry. Writing a CP3 string or closure to the slot is unsupported.

## Returning a handle directly

```c
struct Db;
/** @cp3 handle_output_zero_success */
int open_db(const char *path, struct Db **out);
void close_db(struct Db *db);
```

```ts
const db = sdk.open_db("app.db");
if (!db.isNull()) sdk.close_db(db);
```

The final parameter receives the address of the new connection. With `handle_output_zero_success`, a nonzero `int` status throws before the handle reaches the caller. With a `void` return type, use `@cp3 handle_output_void` for a final handle output. The output slot starts null, so `isNull()` can detect a documented path that leaves it untouched.

## Next step

[Open files and streams](./03-open-files.md) — Pass a CP3 file to C and determine which side closes it.
