---
title: "Native build optimization"
---

CP3 lowers checked source to C++, then invokes Clang. Native compilation and linking apply machine-level optimizations, while caches and dependency selection reduce build costs.

## Contents

- [Backend optimization and profiles](./01-backend-and-profiles.md) — native optimization, LTO, instruction selection and PGO
- [Incremental compilation and linking](./02-incremental-and-linking.md) — fragment reuse, object and header caches and selective dependencies
