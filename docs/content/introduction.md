---
title: Introduction
icon: Lightbulb
---
## Overview

CP3 is a statically typed language that compiles a `.cp3` program ahead of time to a **native executable**. Source code uses TypeScript-shaped syntax; the compiler checks the program, lowers it to C++, and passes the generated code to Clang. The result is a single machine binary, without a virtual machine, a bundled JavaScript runtime, or a separate package that must be installed before the program can run.

Full CP3 installations bundle the native compiler. [Quick start](./quick-start.md) creates a project, and the [JavaScript and TypeScript guide](./for-js-developers/index.md) describes porting existing code.

[Package Management](./package-management/00-overview.md) covers using and publishing CP3 libraries and working with native SDKs.

- **Familiar syntax** — `const`, `let`, typed parameters, classes, interfaces, modules, `async`/`await`.
- **Static checking** — the compiler rejects invalid assignments and calls before any native code is produced.
- **Managed lifetimes without a tracing GC** — reference counting plus compiler lifetime analysis. Source code does not require explicit `delete` calls.
- **All-core serving** — one configuration option (`threads: os.cpus()`) provides an event loop per logical CPU.

## Comparison with other languages

Each mainstream language involves a different trade-off:

| Language | Capabilities | Trade-offs |
| --- | --- | --- |
| **C++** | Complete control over the machine | Templates, smart pointers, header files, a build system, and extensive manual abstraction |
| **Rust** | Memory safety verified at compile time | Ownership and the borrow checker constrain every data structure; a small web service requires a systems programming project |
| **Go** | Rapid development and readable code | A tracing runtime in every binary, with pauses outside the control of the program |
| **JS / TS (Node)** | Direct path from an idea to a running server | Single-threaded execution, no ahead-of-time binary, and coercion semantics that can produce failures at critical points |
| **Python** | Ubiquitous availability and convenience | Interpreter overhead on every hot path, a GIL, and a deployment requirement to install the correct interpreter |

## Design rationale

CP3 is designed to avoid the trade-offs summarized in the preceding table.

Application code retains a TypeScript-shaped syntax rather than a systems-programming syntax. Types are verified by the compiler rather than treated as advisory annotations. Clang emits machine code for direct execution. Reference lifetimes are managed automatically, and local escape analysis removes allocation and reference-counting work that the compiler can prove unnecessary, so the common case does not wait for a collector.

In the recorded health-server benchmark (one Windows 11 x64 machine, October 2026; the result is a snapshot for that run and should not be generalized), CP3 served **15,719 req/s** single-worker and **81,815 req/s** all-core, comparable to hand-written C++, ahead of Go and Node, and approximately **9× Python** in the same single-worker run. The same server source ran on one event loop or on every core by changing one option.

## Capabilities

The following capabilities form part of the language and runtime used by CP3 programs:

- **CPU-intensive multithreading in a single call.** Three intensive jobs execute on separate cores without explicit thread management:

  ```ts
  const [l, h, fib] = parallel.run(
    () => lcm(a, b),
    () => hcf(c, d),
    () => fibonacci(n),
  );
  ```

  `parallel.run` takes nullary closures and returns their results in order. The checker rejects captured mutation and `async` closures.

- **Dynamic arrays with native performance.** `const a: string[] = ["hello"]; a.push("world");` — growable, contiguous storage with capacity growth managed in C++, an automatic reserve hint for proven counted loops, and fixed-width typed arrays for intensive binary workloads.

- **Escape analysis.** The compiler proves objects that never escape their frame, stores them directly, and avoids the heap and reference counting entirely; the allocation does not occur. ([Implementation →](./internal-engineering/03-escape-analysis.md))

| Capability | Result | Significance |
| --- | --- | --- |
| **Escape analysis** | Proven-local objects stored without allocation | The common case requires no ownership traffic ([details](./internal-engineering/03-escape-analysis.md)) |
| **`parallel.*`** | Checked reduction-style CPU parallelism | Intensive work is distributed across every core without data races by construction |
| **Dynamic arrays** | `push`, `reserve`, contiguous storage, typed arrays | JavaScript-level ergonomics with `std::vector` performance characteristics |
| **No tracing GC** | Reference counting plus a non-tracing cycle collector | No stop-the-world pauses; deterministic lifetimes ([details](./internal-engineering/02-no-garbage-collector.md)) |
| **All-core servers** | `createServer({ threads: os.cpus() })` | One event loop per logical CPU, using the same source |
| **Static types** | Checked before code is emitted | Type errors are compile-time facts, not editor hints |
| **One binary** | AOT C++ backend, Clang toolchain | No additional installation is required on the machine that runs the program |
| **Established native libraries** | libuv, uWebSockets, OpenSSL, libsodium, PCRE2 | Entire classes of defects remain in code that CP3 did not write ([libraries](./internal-engineering/05-runtime-libraries.md)) |

CP3 competes with C++ and Rust in this area because it does not introduce its own slow paths. TLS is provided by OpenSSL, HTTP and WebSocket serving by uWebSockets, the reactor by libuv, and cryptography by libsodium — the same native libraries used in industry benchmarks. CP3 implementation effort is concentrated in the language, the checker, and escape analysis, and the fastest available libraries are linked for the remaining functions. **The complete list and integration are documented in [Runtime libraries](./internal-engineering/05-runtime-libraries.md).**

The same approach limits defects: the parts of a networked language that require specialized implementation — TLS, HTTP parsing, regular expressions, JSON numbers, and cryptography — are not reimplemented in the CP3 runtime; they are inherited, pinned, and audited as provided by those libraries. Fewer novel mechanisms result in fewer novel failure modes.

## Example: a CP3 server

The following complete program defines an `/add` route that accepts two numbers and returns their sum:

```ts
import { createServer } from "std/network";
import console from "std/console";

const app = createServer();

app.get("/add", (req, res) => {
  const a = parseFloat(req.query.get("a") ?? "0");
  const b = parseFloat(req.query.get("b") ?? "0");
  res.json({ result: a + b });
});

app.listen(3000, () => {
  console.log("listening on http://localhost:3000");
});
```

To run the program:

```powershell
cp3c run add.cp3
```

From another terminal:

```powershell
curl "http://localhost:3000/add?a=19&b=23"
```

```json
{"result":42}
```

Alternatively, build the program once for distribution to a system without a CP3 installation:

```powershell
cp3c build add.cp3
.cp3\out\add.exe
```

The result is a native executable, with no runtime to install and no additional deployment requirements. When execution must extend beyond one core, change `createServer()` to `createServer({ threads: os.cpus() })` (import `os` from `std/os`); the same source then serves on every logical CPU.

This example combines TypeScript-shaped source code, compiler checks, and native executable output.

## Scope and limitations

The following limitations apply:

- **Compatibility.** CP3 is neither Node nor TypeScript. `std/*` modules are provided by CP3; npm packages cannot be imported into CP3.
- **Automatic memory management.** Deterministic reference counting releases ordinary objects. A localized cycle collector reclaims cycles that the compiler proves safe to inspect. Cycles that cannot be resolved can produce `CP3401`. [Memory management](./internal-engineering/02-no-garbage-collector.md)
- **Performance limits.** CP3 emits native code, but allocation, aliasing, and unmet proof conditions still incur costs. The [optimization pipeline](./internal-engineering/09-optimization-pipeline.md) documents what the compiler proves and what it does not prove.
- **Stack allocation.** Escape analysis handles proven-local cases ([proof rules](./internal-engineering/03-escape-analysis.md)); all other allocations retain the managed path.

## Related documentation

- [Quick start](./quick-start.md) — creating, running, and building an initial project.
- [JS/TS Migration Guide](./for-js-developers/index.md) — the migration reference from TypeScript to CP3.
- [Internal Engineering](./internal-engineering/00-overview.md) — the structure of CP3, the absence of a tracing GC, and the properties proven by the compiler.
- [Compiler design](./internal-engineering/01-compiler-design.md) — the process from a `.cp3` file to the executable.
