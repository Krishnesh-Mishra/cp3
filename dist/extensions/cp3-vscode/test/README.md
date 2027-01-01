# CP3 extension tests

Run `npm test` in this directory with a repository build of `cp3c`.
Set `CP3C` to an absolute compiler path to run against a specific cp3dev
scratch build. Set `CP3_TEST_FILTER=concurrency,snippets` to check the
scheduler, worker, pool and snippet cases.

The default runs the entire suite in one isolated VS Code profile and
workspace. Windows uses a private desktop. Linux needs `xvfb-run`. On macOS
the launcher requests a minimized window. Set `CP3_TEST_VISIBLE=1` to debug
on the current desktop. The test harness never changes your normal profile.

Windows reuses a single matching stable release in `.vscode-test` automatically.
Otherwise `@vscode/test-electron` selects and downloads VS Code as needed.
Set `CP3_TEST_VSCODE` to pin a local executable for an offline run.
Use `CP3_TEST_FILTER` for a comma-separated list of test path fragments.
For example, in PowerShell run

```powershell
$env:CP3_TEST_FILTER = 'autocomplete,code-actions'
npm test
Remove-Item Env:CP3_TEST_FILTER
```

`CP3_TEST_SHARDS` opts into additional parallel hosts. Each host has one
shared harness and language server. The runner records results in
`out/mocha-results.json` and writes progress to `out/test-progress-0.json`.
Scopes use separate project directories so fixtures cannot import another
test's modules. Diagnostics and auto-import tests wait for publication and
indexing to complete, including tests expecting an empty response.

## Adding coverage

Add a `*.test.ts` file under `test/suite`. Use the shared helpers to
register a named assertion for each behavior. For example, from a category
directory one level below `suite` use

```ts
import { completionCases } from "../harness";

completionCases("Record fields", [{
    name: "offers the field of a nested record",
    source: "const user = { profile: { name: \"Mira\" } };\nuser.profile.__CURSOR__\n",
    expectPresent: ["name"],
    expectAbsent: ["profile"],
}]);
```

Run `npm run smoke` for type checking, compiler resolution, grammar and
branding checks. The optional 10,000-file stress fixture uses
`CP3_PERF_BIG=1`.
