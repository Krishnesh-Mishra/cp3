---
title: "Native libraries"
---

## Definition

A **native library** supplies functions that your program can call directly. For example, a database library might open a connection, submit a query and close the connection. Each of those operations has a declaration in a **header**, a file describing the available names and types.

Consider the declaration of a function that counts the bytes in a message.

```c
size_t message_size(const char *text);
```

```ts
import console from "std/console";
import native "messages" as sdk;

const size: usize = sdk.message_size("Hello");
console.log(size); // 5
```

Read the C declaration from the function name outwards. `message_size` takes one argument called `text`. Here `const char *` means the function reads a string. The type to the left of the name, `size_t`, describes the result. In CP3 that result has type `usize`.

The **binding** makes this call available to CP3. Create the binding by installing a compiled SDK or authoring a native source project. A binding belongs to its owning CP3 project and can expose one public interface across several validated native targets. The import selects that binding, and `sdk` is the local name you chose for it.

## C or C++ in the same repository

Use `cp3 init-native` to add a source project under `native/<name>/`. A normal `cp3 run` or `cp3 build` prepares the library and generates its binding in `.cp3/native/<name>/`. [Build C code in a CP3 project](/package-management/03-native-libraries/07-native-source-projects/00-c-in-a-cp3-project/) follows the generated function from its header to a running application, then changes the implementation and verifies the rebuild.

## Terminology

- **SDK** stands for software development kit. It supplies the headers, any compiled libraries and the instructions for using them together.
- A **pointer** identifies a location in memory. C writes a pointer to an integer as `int *`. Depending on the function, that location may hold one integer or the first element of an array.
- An **owner** is responsible for keeping a resource available and releasing it. A **borrower** can use it for a period the owner specifies.
- A **handle** identifies a resource the library manages, such as an open connection. You pass the handle back to the library to perform operations on it.
- A **callback** is a function you supply for the library to call. A callback may run during the original call or in response to a later event.

## Reading the examples

[Installation and calls](./01-install-and-call/index.md) starts with a complete program you can build locally. The following sections pair excerpts from example headers with the corresponding CP3 calls. Unless a page supplies a different import, `sdk` denotes the binding for the header on that page and `console` comes from `std/console`.

A comment containing `@cp3` belongs to a header. It records a rule such as which call releases a callback. If you use a package whose author has already supplied the rule, follow the CP3 example directly. If you create the binding yourself, verify the rule in the library manual before adding it.

## Contents of this chapter

1. [Installation and calls](./01-install-and-call/index.md) — Install a binding, read a declaration and make the first call.
2. [Data and resources](./02-native-data/index.md) — Pass text, arrays and records, then manage the resources a call returns.
3. [Callbacks](./03-callbacks/index.md) — Supply a function to C and decide when it can be released.
4. [Asynchronous native I/O](./04-async-native-io/index.md) — Wait for sockets, callbacks and status changes or run work on another thread.
5. [C++ libraries](./05-cpp/index.md) — Use classes, borrowed objects, containers and function templates.
6. [Writing a binding](./06-binding-authors/index.md) — Describe lifetime rules, diagnose failed calls and measure the cost of a wrapper.
7. [Native source projects](./07-native-source-projects/index.md) — Initialize, compile and publish your own C or C++ code from the CP3 project.

## Related chapters

- [Authoring a package](../02-authoring-packages/01-create-a-package.md#wrap-a-native-binding) explains how to offer a regular CP3 import to the users of a library.
- [Native commands](/cli-and-compiler/01-cli-commands/12-native-projects/) lists the options for both workflows.
- [Native bindings](/internal-engineering/12-native-bindings/) describes how the compiler reads a header and builds the call.
