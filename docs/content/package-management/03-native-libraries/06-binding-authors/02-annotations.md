---
title: "Header annotations"
---

## Applying a rule

A header annotation is a documentation comment immediately before a declaration. It supplies information that the parameter types alone cannot express. For example, two functions may return an `int` and write through a pointer. One uses zero for success. The other uses the return value as an item count. Apply a zero-success rule only to the first.

```c
/** @cp3 scalar_output_zero_success */
int get_count(int id, int *out_count);
```

```ts
const count: i32 = sdk.get_count(7);
```

After editing the header, preview installation again. Check any rejected declarations before replacing the old binding. Never use a lifetime annotation to suppress a missing-release error without first verifying when the library stops using the pointer.

## Results and storage

| Annotation | Required contract |
| --- | --- |
| [`scalar_output_zero_success`](../02-native-data/02-arrays-and-pointers/01-scalar-outputs.md) | An `int` status of zero makes the named scalar outputs valid. |
| [`pointer_length`](../02-native-data/02-arrays-and-pointers/03-pointer-views.md) | The last argument receives the number of elements at the returned pointer. |
| [`byte_buffer`](../02-native-data/01-text-and-bytes/03-buffers.md) | A pointer and capacity identify byte storage. |
| [`retain_buffer group` and `release_buffer group`](../02-native-data/01-text-and-bytes/04-retained-buffers.md) | The release call finishes all native use of the registered byte address. |
| [`buffer_record`](../02-native-data/03-structs-and-unions/02-pixel-data.md) | The SDK borrows an image-shaped record for this call. |
| [`copy_buffer`](../02-native-data/03-structs-and-unions/02-pixel-data.md) | The returned bytes remain readable for a copy of the reported length. |
| [`tagged_union`](../02-native-data/03-structs-and-unions/03-unions.md) | A returned enum identifies the active member of the final union output. |

## Resources and listeners

| Annotation | Required contract |
| --- | --- |
| [`handle_output_status name`](../02-native-data/04-handles/02-status-and-outputs.md) | The named argument is an output slot. Keep the original status when the function returns one. |
| [`handle_output_zero_success` or `handle_output_void`](../02-native-data/04-handles/02-status-and-outputs.md) | A final output receives a handle. The function returns a zero-success `int` or `void`, respectively. |
| [`consume_file`](../02-native-data/04-handles/03-open-files.md) | The function takes responsibility for the stream even on failure. |
| [`synchronous_callback`](../03-callbacks/01-immediate.md) | Every invocation runs on the calling thread before the outer call returns. |
| [`retain_callback group` and `release_callback group`](../03-callbacks/03-paired-operations.md) | The release operation stops all invocations for the group. |
| [`queued_callback stop`](../03-callbacks/06-queued-subscriptions.md) | The SDK supplies a callback context and a matching stop function. The application dispatches queued events. |

Replace `name`, `group` or `stop` with the actual output parameter name, a shared identifier or the exact unregister function name, respectively. The linked pages give the declarations and CP3 calls for each case.

## Next step

[Diagnosing a native call](./03-diagnostics.md) — Distinguish an installation error from a missing library or a runtime failure.
