---
title: "Your first CP3 program"
---
## Create and run a project

Install a [full CP3 distribution](../cli-and-compiler/05-native-toolchains.md), which includes the Clang toolchain. Then create a project:

```sh
cp3 init word-report --yes
cd word-report
cp3 run
```

Replace `src/index.cp3` with this program:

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
console.log(report.name);
console.log(ranked(report).join(", "));
```

```sh
cp3 check
cp3 run
cp3 build
```

The output is `Ada` followed by `13, 8, 5`. The scaffold's `package.json` selects the entry file and type system. `check` validates source and imports, `run` builds and starts it, and `build` produces the executable under `.cp3/out`. Use `cp3c` in place of `cp3` if that is the name on your PATH. See [Quick start](../quick-start.md) for project layout and [CLI commands](../cli-and-compiler/01-cli-commands.md) for options.
