---
title: Native libraries
---

A native SDK supplies headers that describe its API. A separately compiled SDK also supplies libraries to link and may require runtime files. Use `cp3c native-install` to make supported declarations available to CP3 through `import native`. Start with one SDK function, then publish a CP3 package that calls it if others need the same integration.

1. [Install and call a native library](./01-install-and-call.md)
2. [Pass values and bytes](./02-pass-values-and-bytes.md)
3. [Adapt pointers, handles, and callbacks](./03-adapt-native-apis.md)
4. [Asynchronous native I/O with std/io](./04-async-native-io/index.md)
5. [Run blocking libraries on a worker](./05-blocking-libraries-and-workers.md)
6. [Macros and constants](./06-macros-and-constants.md)
7. [Pass an open file to C](./07-file-handles.md)
8. [Pass fixed and variable arrays](./08-array-parameters.md)
9. [Read and write native text](./09-wide-text.md)
10. [Read a table of C strings](./10-string-tables.md)
11. [Receive a status and an output handle](./11-status-and-handles.md)
12. [Choose a callback lifetime](./12-callback-contracts.md)
13. [Call a function with an immediate callback](./13-synchronous-callbacks.md)
14. [Describe a registration and its release](./14-callback-pairs.md)
15. [Keep and release a callback](./15-manual-registration.md)
16. [Transfer callback ownership](./16-transfer-callbacks.md)
17. [Receive events from C threads](./17-thread-callbacks.md)
18. [Drain a queued subscription](./18-queued-subscriptions.md)
19. [Find declarations in included headers](./19-included-headers.md)
20. [Check a native status code](./20-enum-status.md)
21. [Pass a function supplied by C](./21-sdk-function-pointers.md)
22. [Keep a buffer alive across calls](./22-buffer-lifetimes.md)
23. [Diagnose a native call](./23-diagnose-calls.md)
24. [Avoid unnecessary data copies](./24-native-performance.md)
25. [Wrap a native binding in a package](../02-authoring-packages/01-create-a-package.md#wrap-a-native-binding)

Use a direct call for work that returns promptly. If the library works in nonblocking steps, blocks until done, calls back on completion, or reports status, match it to a `std/io` pattern in the asynchronous native I/O sub-chapter. If a call may block and you need the main event loop to stay responsive, use `io.runBlocking` for capture-free scalar jobs or give the work to a worker file and send results back over its message channel.
