---
title: Native libraries
---

A native SDK supplies headers that declare functions and, for a compiled library, artifacts that provide their implementation. `cp3c native-install` reads the SDK you provide and creates an importable binding. A CP3 package can then expose a public API that suits the library's callers.

1. [Install and call a native library](./01-install-and-call.md)
2. [Pass values and bytes](./02-pass-values-and-bytes.md)
3. [Adapt pointers, handles, and callbacks](./03-adapt-native-apis.md)
4. [Wait for a native socket with std/io](./04-socket-readiness.md)
5. [Run blocking libraries on a worker](./05-blocking-libraries-and-workers.md)

Use a direct call for work that returns promptly. If the library supports nonblocking steps and gives you a socket descriptor, use `std/io` between steps. If a call may block and you need the main event loop to stay responsive, give the work to a worker and send results back over its message channel.
