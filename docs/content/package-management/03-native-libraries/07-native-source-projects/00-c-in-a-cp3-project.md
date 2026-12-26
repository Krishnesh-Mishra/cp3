---
title: "Build C code in a CP3 project"
---

A CP3 application can keep its C source and CP3 source in the same repository. The application owns the native library. Its **public header** declares which functions callers can use. Its **implementation** defines what those functions do. CP3 builds the library, reads the header to generate a binding and links the application to the result.

## Create the two source directories

```sh
cp3 init sensor-app --yes
cd sensor-app
cp3 init-native --name sensor --language c --build-mode cp3 --bundle-source --yes
```

The first command creates the application. The second initializer adds a native project to it. Run the initializer once for each binding name.

```text
sensor-app/
  package.json
  lock.json
  src/
    index.cp3
  native/
    sensor/
      native-project.json
      include/sensor.h
      src/sensor.c
```

The application manifest now contains `"native": ["sensor"]`. The root `lock.json` records `native/sensor` as the source of the binding. No compiled target is recorded until a build succeeds.

`--bundle-source` controls whether a published package can supply the C source to consumers. An application can build its own local C files with either setting.

## Read the generated C files

The initializer writes this declaration in `native/sensor/include/sensor.h`, inside guards that also allow C++ callers.

```c
int cp3_sensor_add(int left, int right);
```

The corresponding definition in `native/sensor/src/sensor.c` includes that header.

```c
#include "sensor.h"

int cp3_sensor_add(int left, int right) {
    return left + right;
}
```

The name `sensor` identifies the library. The name `cp3_sensor_add` identifies one function in it. These names have different roles in an import.

## Call the function

Replace `src/index.cp3` with the following program.

```ts
import console from "std/console";
import native "sensor" as sensor;

console.log(sensor.cp3_sensor_add(20, 22));
```

Run the application from `sensor-app/`.

```sh
cp3 run
```

The program prints `42`. The build performs four operations.

1. CP3 discovers `native/sensor/native-project.json`. Its `headers` list identifies the public header. With no explicit `sources` list, CP3 collects supported C and C++ files below `src/` in that project.
2. CP3 compiles the implementation and produces the library files required by the current target.
3. CP3 generates and validates the binding under `.cp3/native/sensor/`. The lockfile records the target, build inputs and snapshot integrity.
4. The CP3 import resolves to that binding. CP3 checks the function call, links the application and starts it.

A separate `native-install` step is unnecessary. That command imports an SDK you have already obtained. Here the project itself produces the SDK. A directory containing only a loose `.c` file has no project manifest and will not be discovered.

## Verify a rebuild

In `native/sensor/src/sensor.c` change the return statement to `return left + right + 1;` and run `cp3 run` again. The program prints `43`. Restore the original expression and run once more to obtain `42`.

The header did not change. The build still had to replace the compiled implementation. On a subsequent run with unchanged inputs, CP3 can reuse the validated SDK. Use `cp3 run` or `cp3 build` after editing C. A standalone `cp3 check` checks CP3 source against available declarations and does not perform this build.

## Keep the inputs and outputs separate

| Path | Purpose |
| --- | --- |
| `native/sensor/` | Edit the source, public headers and build description here. |
| `.cp3/native/sensor/` | Generated declarations, metadata and validated target files. Preserve the snapshot with its lock record when sharing it. |
| `.cp3/out/` | Application executable and any runtime libraries copied for it. |

For C++, choose `--language cpp` when initializing the binding. For a library with its own build command see [External builds](./03-external-builds.md). [Development watching and rebuilds](./04-development-and-rebuilds.md) explains when an edit restarts a running program.
