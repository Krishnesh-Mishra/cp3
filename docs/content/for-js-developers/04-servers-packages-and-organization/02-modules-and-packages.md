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
export function triple(x: f64): f64 {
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

For dependencies, see [Package Management](/package-management/00-overview). A Node package that uses V8 or Node APIs needs a CP3 replacement or an adapter to the relevant native library.

## Porting workflow

1. Run `cp3 check` and correct the **first** diagnostic; later diagnostics are usually cascading errors.
2. `cp3 check` does not prove native linking; use `cp3 run` to verify the full build.
3. Port one module at a time; add tests for external input shapes (JSON, files, query strings), numeric limits, and error paths as each module is ported.

See [Modules](/language/15-modules-and-imports/01-importing-and-exporting-modules/) for the full import rules.

See the [standard-library index](/standard-library/00-overview/) for the exact surface of each `std/*` module.
