---
title: Native bindings
---

`native-install` produces a description of external declarations and the build inputs needed to call them. The application's native import then loads that description, checks calls, and emits C++ that the toolchain compiles and links.

| Stage | Implementation |
| --- | --- |
| [SDK discovery](./01-sdk-discovery.md) | Resolve headers, paths, target, libraries, and libclang. |
| [Binding generation](./02-binding-generation.md) | Parse declarations, map signatures, and write the generated interface and metadata. |
| [Compilation and linking](./03-compilation-and-linking.md) | Read bindings, lower native calls, and apply build and runtime library inputs. |
| [Callback ownership](./04-callback-ownership.md) | Track retained closures, transfer ownership and deliver foreign-thread notifications. |

For the command and usage examples, see [Native libraries](/package-management/03-native-libraries/).
