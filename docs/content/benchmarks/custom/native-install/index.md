---
title: "Native Install"
---
Choose **Compatibility** to see which declarations CP3 imports from each
SDK. The first two tables count function names reported by CP3. A separate
inventory checks the external C functions Clang found, including any that
CP3 omitted. The language comparison uses generated symbols with matching
argument and return types. An accepted name still needs a working call
with the library's data, ownership and linking requirements.

Choose **Speed** to compare complete calls into one shared C library.
Each language runs the same operations and checks its answers. Times
include preparing arguments inside the loop and reading the results.
Lower values indicate fewer nanoseconds per call.

## Cases

- [compatibility](./01-compatibility.mdx)
- [speed](./02-speed.mdx)
