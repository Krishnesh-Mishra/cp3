---
title: "Functions, calls and specialization"
---

Semantic analysis and code generation use resolved call targets, types and effect restrictions to select specialized calling forms.

## Contents

- [Effect analysis and devirtualization](./01-effects-and-dispatch.md) — call summaries, direct dispatch and native purity attributes
- [Callback and generic specialization](./02-callbacks-and-generics.md) — concrete callable types and private generic borrowers
- [Native call lowering](./03-native-call-lowering.md) — borrowed data and temporary allocation avoidance
