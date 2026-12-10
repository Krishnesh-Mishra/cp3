---
title: "Create and run"
---
## Create the project

```sh
cp3 init word-report --yes
cd word-report
cp3 run
```

The scaffold writes `package.json` and `src/index.cp3`. The manifest fields that matter for a JS port:

- `"main"`: `"src/index.cp3"` - the entry file selected when no path is given
- `"typeSystem"`: `"typescript"` by default - the type vocabulary; chapter 2 covers `"native"`

`package.json` in CP3 is project metadata. No npm install step runs it.

## Replace the entry file

```ts
import console from "std/console";
import JSON from "std/json";

interface Report {
  name: string;
  scores: number[];
}

function ranked(report: Report): number[] {
  const scores = report.scores.slice();
  scores.sort((left, right) => left > right);
  return scores;
}

const report = JSON.parse<Report>('{"name":"Ada","scores":[8,13,5]}');
console.log(report.name);            // Ada
console.log(ranked(report).join(", ")); // 13, 8, 5
```

Two spellings are introduced here and are covered in later pages: `JSON.parse<Report>` (chapter 3) and the boolean sort comparator (chapter 2). The remaining spelling is standard TS.

```sh
cp3 check   # type-check only
cp3 run     # build and start it
cp3 build   # only produce the executable in .cp3/out/
```

**Recap:** `init` scaffolds, `check` proves types only, `run` builds and starts, `build` only links. **Next:** [Console, Math, and builtins](./02-console-math-and-builtins.md).
