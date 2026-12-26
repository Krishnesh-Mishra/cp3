---
title: Error codes
---
A diagnostic reports a code, a severity, a message and a source location when available. Each page describes a condition the compiler checks and how to investigate it.

For example, [CP3422](./40-types/cp3422.md) identifies an unacknowledged heterogeneous union. [CP3423](./40-types/cp3423.md) covers array storage and [CP3424](./40-types/cp3424.md) identifies an invalid acknowledgement category.

| Range | Group | What stage of the compiler reports it |
| --- | --- | --- |
| [CP3001](./01-internal/cp3001.md) | Internal | A compiler bug — please report it (see the page). |
| [CP3101–CP3107](./10-lexical/cp3101.md) | Lexical | The lexer, which tokenizes the source text. |
| [CP3201–CP3209](./20-syntax/cp3201.md) | Syntax | The parser, which checks source structure. |
| [CP3301–CP3307](./30-names/cp3301.md) | Names and resolution | The checker that looks up what each name refers to. |
| [CP3401–CP3424](./40-types/cp3401.md) | Types | The checker that verifies values match their declared types. |
| [CP3501–CP3521](./50-statements/cp3501.md) | Statements and control flow | The checker for `if`, loops, `return`, `throw` and friends. |
| [CP3601, CP3604–CP3610, CP3620–CP3625](./60-modules/cp3601.md) | Modules, imports and type queries | Import resolution, plus questions about a type's shape (`keyof`, indexed access). |
| [CP3701–CP3709](./70-classes/cp3701.md) | Classes and interfaces | The checker for class and interface definitions. |
| [CP3801–CP3809](./80-banned/cp3801.md) | Banned JavaScript patterns | Habits from JavaScript that CP3 deliberately does not allow. |
| [CP3901–CP3916](./90-concurrency/cp3901.md) | Concurrency | Safety rules for `parallel.*` and worker threads. |

The ranges group related diagnostics. Some numbers within them are unused. Read the severity and source span with the code. A warning and an error have different effects on whether a build can continue.
