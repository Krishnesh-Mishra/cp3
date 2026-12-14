---
title: "JS/TS Migration Guide"
chapter: Welcome
icon: Code2
---
CP3 compiles TypeScript-shaped `.cp3` source ahead of time into a native executable. There is no Node runtime to install and no npm loader: `std/*` is the CP3 standard library, and npm packages do not import into CP3.

Most TS spelling is unchanged: `const`/`let`, functions and arrow functions, classes and interfaces, `async`/`await`, `import`/`export`, and template literals. This guide covers only the differences.

## In this guide

- [First CP3 program](./01-your-first-program/index.md) - create a project, check it, run it, build it
- [Rules that change](./02-rules-that-change/index.md) - bindings, equality, coercion, banned TS spellings, sorting, strings, native numeric types
- [Data, errors, and finding APIs](./03-data-errors-and-apis/index.md) - files, typed JSON, errors and async, then the Node-to-`std/*` map
- [Servers, packages, and organizing code](./04-servers-packages-and-organization/index.md) - an HTTP endpoint, local modules, and CP3 packages

Begin with chapter 1 for the commands and imports. Read chapter 2 before porting code.
