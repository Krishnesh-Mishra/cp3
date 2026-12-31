<div align="center">

# CP3

### Write like TypeScript. Run native.

A surface-level language for building high-performance applications.

**Native executables · No tracing GC · C and C++ interoperability · Batteries included**

[Get started](./docs/content/quick-start.md) · [Documentation](./docs/content/introduction.md) · [AI documentation (llms.txt)](https://krishnesh-mishra.github.io/cp3/llms.txt) · [Benchmarks](./benchmarks/custom/results.md) · [Examples](./examples) · [Download](https://github.com/Krishnesh-Mishra/cp3/releases/latest)

</div>

## What is CP3?

CP3 is a statically typed programming language for building services, command-line tools, and native applications. Write familiar TypeScript-style code with interfaces, generics, closures, and `async/await`. CP3 compiles it ahead of time into a native executable.

You can hand someone your program and they can run it without installing CP3, a JavaScript engine, or a virtual machine.

## “AI can write Rust for me. Why use CP3?”

You can, and well-written Rust will probably match or beat CP3 on speed. If you already know Rust, C or C++, use it.

But writing code is no longer the hard part. With AI, even a non-programmer can produce a working app. The hard part comes two months later, when something breaks and you have to find the bug, fix it and keep the project maintainable. If AI can't solve it and you can't read the code, you're stuck.

CP3 is built for that moment. If you know TypeScript, the code will look familiar: interfaces, classes, closures and `async/await`. There's no borrow checker to learn and most memory management is automatic, so you can follow what your app is doing and still ship a native executable.

Some people, Elon Musk among them, predict that AI will one day write machine code directly. Maybe it will. Until you can trust it to fix every bug it creates, someone still has to understand the software, and that someone should be able to be you.

## Why three pluses?

There was C. Then came C++. And if you squint at the `#` in C#, you can see four plus signs stacked in a square. C# designer Anders Hejlsberg [once explained the wordplay](https://www.cse.sc.edu/~mgv/csce330f23/pres/az.pdf#page=15).

**So what happened to C+++?**

That's the spot we wanted. We wanted to make everyday application code easier to write than C++, while keeping native compilation and avoiding the tracing garbage collector familiar to C# developers.

**C+++ → CP3.** 

I would call CP3 a **surface-level language**. At the surface, you work with familiar objects, functions, and promises.

## A native web server in a few lines

```ts
import { createServer } from "std/network";
import console from "std/console";

const app = createServer();

app.get("/hello/:name", (req, res) => {
  const name = req.params.get("name");
  res.json({ message: `Hello, ${name}!` });
});

app.listen(3000, () => {
  console.log("Listening on http://localhost:3000");
});
```

This server handles HTTP requests on one event loop and returns a JSON response for each matching route.

[Download CP3](https://github.com/Krishnesh-Mishra/cp3/releases/latest), save the example as `main.cp3`, and run it.

```sh
cp3c run main.cp3
```

Open [localhost:3000/hello/Ada](http://localhost:3000/hello/Ada) and you'll get `{"message":"Hello, Ada!"}`.

Ready to ship? Stop the server and build a release executable.

```sh
cp3c build main.cp3
```

You'll find it in `.cp3/out/`.

**[Start your first project →](./docs/content/quick-start.md)**


#### Slight Personal Adivce
I would suggest to read the [Home Page](https://krishnesh-mishra.github.io/cp3/) because with better UI, You can understand features better way , if you want to continue here you're welcome to read.


## Why use CP3?

### Native performance

CP3 compiles programs to native executables. It uses escape analysis, loop fusion, range streaming, and callback specialization to reduce allocations and repeated work. Release builds also support link-time and profile-guided optimization.

[Inside the compiler →](./docs/content/internal-engineering/06-optimization-inventory/index.md)

### Automatic memory management without a tracing GC

Write classes, arrays, and closures without managing allocations by hand. CP3 combines reference counting, compiler-assisted lifetime analysis, and localized collection of supported reference cycles.

[How CP3 manages memory →](./docs/content/internal-engineering/06-optimization-inventory/03-ownership-and-garbage-collection.md)

### Bring your C and C++ libraries

Use supported C and C++ APIs from any CP3 project. To keep C or C++ source in the same repository, [add a native source project](./docs/content/package-management/03-native-libraries/07-native-source-projects/00-c-in-a-cp3-project.md). For an existing library, supply the SDK headers and compatible libraries, then use `native-install` to create the binding for your project.

For example, given a compiled C library that exports `int demo_add(int, int)`, install its header and library in a CP3 project.

```sh
cp3c native-install ./sdk/include/demo.h --name demo_c --lib-dir ./sdk/lib --link demo
```

Then call it from CP3.

```ts
import native "demo_c" as sdk;

const left: i32 = 20;
const right: i32 = 22;
const sum: i32 = sdk.demo_add(left, right);
```

Use the [included header paths](./docs/content/package-management/03-native-libraries/01-install-and-call/02-header-names.md) to find declarations from another header. The guide shows how to [pass an open file](./docs/content/package-management/03-native-libraries/02-native-data/04-handles/03-open-files.md), [read a status and handle](./docs/content/package-management/03-native-libraries/02-native-data/04-handles/02-status-and-outputs.md), and [choose a callback lifetime](./docs/content/package-management/03-native-libraries/03-callbacks/index.md).

Publish a `.cp3pak` with a CP3 API so other developers can use the SDK through a regular import. The package can carry the binding and SDK assets. Document any libraries or drivers users need to install separately.

[Native library guide](./docs/content/package-management/03-native-libraries/index.md) · [Package a native binding](./docs/content/package-management/02-authoring-packages/01-create-a-package.md#wrap-a-native-binding)

### Batteries included

Build an HTTPS API, stream a file, open a WebSocket, or compute a SHA-256 digest with the standard library. CP3 brings **uWebSockets, simdjson, Glaze, libuv, oneTBB, and libsodium** together behind familiar APIs.

For example, one line gives you SIMD-accelerated JSON parsing and runtime validation against your CP3 interface.

```ts
import JSON from "std/json";

interface User {
  name: string;
  age: i32;
}

const user = JSON.parse<User>(`{"name":"Ada","age":36}`);
```

[Standard library](./docs/content/api-reference/standard-library/00-overview.md) · [Native libraries under the hood](./docs/content/internal-engineering/05-runtime-libraries/index.md)

### Use the whole machine

Handle concurrent I/O with `async/await`, move CPU-intensive work to native worker threads, and serve HTTP requests across multiple cores in one process. Use `cp3 create server-multithreaded my-server` to start a [worker cluster](./docs/content/standard-library/25-concurrency/06-http-worker-clusters.md) with one server per worker.

### Ship a native executable

Build for your target platform and distribute the executable with any external native libraries it needs. After installing CP3 and restoring project dependencies, you can build offline.

## How fast is CP3?

CP3 recorded higher throughput than Go, Node.js, Java, and Python on our multi-core HTTP benchmark. On the JSON workload below, it also recorded the lowest median time and peak memory use among the five implementations.

**Multi-core HTTP · requests per second · higher is better**

```text
CP3       ████████████████████  69,962
C++       ████████████████████  69,646
Rust      █████████████████     59,953
Go        ███████████████       53,039
Python    ███████████           39,846
Fastify   ███████████           37,153
Node.js   █████████             30,963
Java      ████████              28,846
```

**20,000 JSON round trips · lower is better**

```text
          Median time                  Peak memory
CP3       ██████                78 ms    6.3 MiB
Node.js   ████████             106 ms   40.8 MiB
Go        ███████████          146 ms   14.0 MiB
Java      ████████████████     227 ms  155.7 MiB
Python    ████████████████████ 277 ms   12.7 MiB
```

*December 2026 snapshot. The HTTP test recorded one run per implementation, with 12 request errors for C++ and zero for the others. The JSON test used ten runs and verified matching output. Timings varied substantially between runs.*

[Full results, including workloads where other languages lead](./benchmarks/custom/results.md) · [Methodology](./benchmarks/README.md) · [Source](./benchmarks/custom)

## Where does CP3 fit?

If you've ever enjoyed writing TypeScript and then considered rewriting a service or CLI in a systems language for performance, CP3 was built for you.

| Coming from | What CP3 offers |
| --- | --- |
| **JavaScript or TypeScript** | Familiar syntax, native executables, and multi-core HTTP serving in one process. |
| **Python** | Ahead-of-time compilation for CPU-intensive application code and direct access to native SDKs. |
| **Go** | Native deployment with classes, familiar async syntax, and automatic memory management without a tracing GC. |
| **Java or C#** | Familiar object-oriented abstractions with native compilation and reference-counted lifetimes. |
| **Rust or C++** | Native library access with automatic lifetime management and fewer ownership decisions in everyday application code. |

CP3 is a young language with its own package ecosystem. TypeScript developers will recognize much of the syntax, though npm packages don't import directly. [See what's different →](./docs/content/for-js-developers/index.md)

## Native numeric types

CP3 uses one native numeric type system in every file and package. Integer literals start at `i32` and widen to hold their exact value. Fractional literals default to `f64`, and APIs retain declared widths such as `usize` for collection lengths.

```ts
const count = 5;       // i32
const ratio: f64 = 2.5;
const ids: u64[] = [9007199254740993];
const size = ids.length; // usize
```

Use `parseTo<T>(text)` for checked parsing and conversions. See [native scalar types](./docs/content/language/04-numbers/index.md).

## One toolchain, from first edit to release

CP3 includes a package manager, formatter, test runner, language server, debugger, and incremental build system.

```sh
cp3c init hello-world --yes
cd hello-world
cp3c dev
```

Save a file and CP3 rebuilds your application. If you introduce a compile error, the last successful build keeps running while you fix it.

## Explore CP3

**[Quick start](./docs/content/quick-start.md)** · [Language guide](./docs/content/language/00-overview.md) · [Standard library](./docs/content/api-reference/standard-library/00-overview.md) · [Examples](./examples) · [Internal engineering](./docs/content/internal-engineering/00-overview.md)

CP3 is under active development. Feedback, contributions, and reproducible benchmarks are welcome.
