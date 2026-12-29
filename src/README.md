# Compiler source layout

Run `.\cp3dev.cmd build` from the repository root. Generated files belong in
the managed compiler tree. Add a translation unit to its module's CMake file.

| Directory | Responsibility |
| --- | --- |
| `app/` | Executable entry point and Windows resources |
| `cli/` | Commands, build pipeline, packaging and editor integration |
| `lsp/` | Language server protocol and language intelligence |
| `dap/` | Debug adapter protocol and debugger sessions |
| `common/` | Shared interfaces, diagnostics and metadata |
| `lexer/`, `parser/`, `modules/` | Tokens, syntax trees and module resolution |
| `sema/`, `codegen/` | Semantic checking and C++ generation |
| `language/` | Feature-specific code shared across compiler stages |
| `runtime/`, `std/` | Runtime support and standard library features |

## Module boundaries

For a compiled module named `example`, declare the target `cp3_example`
in `example/CMakeLists.txt`. Export its supported interface through
`example/include/cp3/`. Keep implementation files in `example/src/`
and private headers in `example/src/detail/`. Use descriptive lowercase
file names with underscores, such as `session_queries.cpp`.

List sources explicitly. Mark include paths and dependencies private unless
consumers need them to compile a public header. Keep feature-specific files
in their existing language or standard library directory when several stages
use the same feature. Register a new module in the parent CMake file before
its consumers.
