---
title: "Return and unreachable paths"
---
`return` exits the current function. A non-`undefined`-returning function must provide a value on every required path; the analyzer reports returns outside a function (`CP3501`) and missing return paths (`CP3504`). A `return` inside `finally` does not override the pending completion — the value is discarded and the compiler flags the pattern with a warning (`CP3510`). See [Errors and exceptions](../../06-modules-and-errors/02-errors.md).
