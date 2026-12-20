---
title: Receive a status and an output handle
---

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

Here `devPtr` is a field containing an opaque handle. Pass it to the library that created it. A device address can identify memory that the CPU cannot read. Use the SDK's transfer functions to read or write device memory and its deallocation function when finished.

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

Repeat the command-line option for additional output parameters. Use only genuine writable output slots. A `void **` argument can also mean a list of input addresses. In that case see [typed arguments](./03-adapt-native-apis.md#pass-a-list-of-typed-arguments).
