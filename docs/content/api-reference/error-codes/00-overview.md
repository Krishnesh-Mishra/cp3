---
title: Error codes
---
When compilation fails, the compiler prints a numbered diagnostic such as `CP3401`. Each code has one page in this section stating what went wrong, showing the minimal example that triggers it, and describing the correction.

Codes need not be learned in advance. When a code is printed, its page should be consulted: the opening paragraphs state the problem, the minimal example shows the trigger, and the fix section gives the correction. The [language guide](/language/00-overview) treats the underlying rules in full.

| Range | Group | What stage of the compiler reports it |
| --- | --- | --- |
| [CP3001](./01-internal/cp3001.md) | Internal | A compiler bug — please report it (see the page). |
| [CP3101–CP3107](./10-lexical/cp3101.md) | Lexical | The lexer, which tokenizes the source text. |
| [CP3201–CP3209](./20-syntax/cp3201.md) | Syntax | The parser, which checks source structure. |
| [CP3301–CP3307](./30-names/cp3301.md) | Names and resolution | The checker that looks up what each name refers to. |
| [CP3401–CP3421](./40-types/cp3401.md) | Types | The checker that verifies values match their declared types. |
| [CP3501–CP3521](./50-statements/cp3501.md) | Statements and control flow | The checker for `if`, loops, `return`, `throw` and friends. |
| [CP3601–CP3610, CP3620–CP3625](./60-modules/cp3601.md) | Modules, imports and type queries | Import resolution, plus questions about a type's shape (`keyof`, indexed access). |
| [CP3701–CP3709](./70-classes/cp3701.md) | Classes and interfaces | The checker for class and interface definitions. |
| [CP3801–CP3809](./80-banned/cp3801.md) | Banned JavaScript patterns | Habits from JavaScript that CP3 deliberately does not allow. |
| [CP3901–CP3916](./90-concurrency/cp3901.md) | Concurrency | Safety rules for `parallel.*` and worker threads. |

Codes are never renumbered, and some numbers between ranges are unused (for example there is no CP3903). A code without a page should be reported as a documentation defect.
