---
title: "Modules and packages"
---
## Local modules: import/export, with the extension

| JS / Node | CP3 |
| --- | --- |
| `const { triple } = require("./lib/math")` | `import { triple } from "./lib/math.cp3";` - include the `.cp3` extension |
| `module.exports = ...` | `export function triple(...) { ... }` / `export default ...` |

```ts
// src/lib/math.cp3
export function triple(x: number): number {
  return x * 3;
}
```

```ts
// src/index.cp3
import console from "std/console";
import { triple } from "./lib/math.cp3";

console.log(triple(3)); // 9
```

Declare stable types on exported functions. Importers, including other packages, are checked against that surface.

## Packages: publishing and installing a `.cp3pak`

```sh
cp3 init my-library --yes --type package
cp3 publish                     # builds the package archive: .cp3/out/my-library.cp3pak
cp3 install path/to/my-library.cp3pak
```

- npm packages do not import into CP3. A Node package that depends on V8/Node APIs needs a CP3 replacement, or a native binding in a native-mode package (`import native`, chapter 2).
- CP3 packages and native libraries use separate import paths; a downloaded `.cp3pak` is a source package installed into the consuming project.

## Porting workflow

1. Run `cp3 check` and correct the **first** diagnostic; later diagnostics are usually cascading errors.
2. `cp3 check` does not prove native linking; use `cp3 run` to verify the full build.
3. Port one module at a time; add tests for external input shapes (JSON, files, query strings), numeric limits, and error paths as each module is ported.

See [Packages and .cp3pak](/cli-and-compiler/12-packages/) and [Modules](/language/06-modules-and-errors/01-modules/) for the full rules.

**Recap:** relative imports carry `.cp3`; publishing and installing replace npm; check types first, then run. That is the migration loop. See the [standard-library index](/standard-library/00-overview/) for the exact surface of each `std/*` module.
