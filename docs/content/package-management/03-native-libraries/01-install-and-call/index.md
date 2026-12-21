---
title: "Installation and calls"
---

## Definition

**Installation** creates a binding in your CP3 project. Its name is the string you will use in `import native`. The binding describes which functions you can call and the arguments each one accepts.

A library can contain the whole implementation in its header. This example uses such a library so that the header and the CP3 program are the only two files you need to write.

## Create the header

Save the following file as `demo.hpp` in your project directory.

```cpp
#pragma once

namespace demo {
inline int increment(int value) {
    return value + 1;
}
}
```

The function `increment` accepts an integer and returns the next integer. The C++ namespace `demo` groups the library's functions. The `.hpp` extension identifies a C++ header.

## Install the binding

```sh
cp3c native-install ./demo.hpp --name demo --dry-run --verbose
cp3c native-install ./demo.hpp --name demo
```

1. The first command previews the declarations CP3 can import. Check the report for `increment`. A dry run leaves the project unchanged.
2. The second command writes the binding to `.cp3/native/demo/`. The file `index.cp3` lists the available CP3 names and signatures.
3. The name `demo` comes from `--name`. A different installation name changes the import string.

## Make the call

Save this file as `main.cp3` alongside the header.

```ts
import console from "std/console";
import native "demo" as sdk;

const value: i32 = 41;
const result: i32 = sdk.increment(value);
console.log(result);
```

```sh
cp3c check main.cp3
cp3c run main.cp3
```

The program prints `42`. The binding uses `i32` for each C++ `int` in this example. The check verifies the call against that signature. Running the program also verifies that the native toolchain can build and execute it.

## Contents of this section

1. [Compiled libraries](./01-compiled-libraries.md) — Build a C archive or use an installed SDK.
2. [Names and included headers](./02-header-names.md) — Find an imported function in a header that includes other headers.
3. [Numbers and return types](./03-scalar-types.md) — Select the integer width, signedness and precision.
4. [Status codes and global variables](./04-status-and-globals.md) — Check a named result and read or change a library setting.
5. [Macros and constants](./05-macros.md) — Call expression macros and follow function aliases.
6. [Variable argument lists](./06-argument-lists.md) — Match each value to a format string or a list of addresses.
7. [SDK targets and platform support](./07-sdk-targets.md) — Install compatible variants for multiple platforms.
