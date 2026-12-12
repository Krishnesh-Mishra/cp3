---
title: Native libraries
---

A native SDK supplies headers that describe its API. A separately compiled SDK also supplies libraries to link and may require runtime files. Use `cp3c native-install` to make supported declarations available to CP3 through `import native`. Start with one SDK function, then publish a CP3 package that calls it if others need the same integration.

1. [Install and call a native library](./01-install-and-call.md)
2. [Pass values and bytes](./02-pass-values-and-bytes.md)
3. [Adapt pointers, handles, and callbacks](./03-adapt-native-apis.md)
4. [Wait for a native socket with std/io](./04-socket-readiness.md)
5. [Run blocking libraries on a worker](./05-blocking-libraries-and-workers.md)
6. [Wrap a native binding in a package](../02-authoring-packages/01-create-a-package.md#wrap-a-native-binding)

Use a direct call for work that returns promptly. If the library supports nonblocking steps and gives you a socket descriptor, use `std/io` between steps. If a call may block and you need the main event loop to stay responsive, give the work to a worker and send results back over its message channel.
