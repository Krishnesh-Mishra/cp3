# Execution tests

Run the execution area through the suite runner:

```powershell
python tests/runner/test_suite.py --area executions
python tests/runner/test_suite.py --area executions -- --list-cases
python tests/runner/test_suite.py --area executions -- --filter executions/string/
```

Group compatible execution checks by feature. Put small, behavior-named
modules under `methods/` when a feature needs more than one file. The project
entry point calls the checks in a fixed order, and `output.json` records the
expected stdout and exit code. Keep independent fixtures for checks that
depend on diagnostics, process exit, a fresh process, or different build options.

Each feature has its own minimal package manifest. This keeps shared compiler
artifacts scoped to the feature and lets the runner execute different features
in parallel. Fixtures with their own package manifests keep those settings.

Use kebab-case paths that describe the feature or behavior and descriptive
lower camel case names for CP3 functions. Keep existing expectation output
when migrating a case. If a shared project adds labels, compare its results
against each original fixture.

| Original fixture | Replacement check |
| --- | --- |
| `array-apis/sort_objects_comparator_sort_objects_comparator` | `array` / comparator sorting |
| `array-apis/sort_objects_default_sort_objects_default` | `array` / default sorting |
| `array-apis/tosorted_objects_default_tosorted_objects_default` | `array` / sorted copy |
| `array-apis/tostring_basic_tostring_basic` | `array` / primitive formatting |
| `array-apis/tostring_empty_and_strings_tostring_empty_and_strings` | `array` / empty and missing elements |
| `array-apis/tostring_nested_tostring_nested` | `array` / nested formatting |
| `string-apis` | `string` / seven named method sections |
| `stdlib/console_1_console_1` | `stdlib/console` / message, formatting, structured output, and terminal checks |
| `stdlib/console_user_console_user_binding_console_user_binding` | `stdlib/console/shadowed-console` / user-defined console binding |
| `stdlib/console_event_console_event_unknown_error_console_event_unknown_error` | `errors/stdlib/console/unknown-event` |
| `stdlib/console_on_console_on_computed_event_error_console_on_computed_event_error` | `errors/stdlib/console/computed-event-name` |
| `arrays-strings/binary-search-rejects-unsorted-array` | `errors/array/binary-search-rejects-unsorted-array` (nonzero exit; lives with the diagnostics) |
| `arrays-strings/iteration-and-missing-values` | `array` / `methods/iteration-and-missing-values` check (the `for await` is awaited in place, preserving output order) |
| `arrays-strings/optimization-regressions`, `join-stages-last-use`, `join-preserves-last-use-before-write` | `array` / `methods/optimization-*` checks under the `array.optimization` label block |
| `arrays-strings/string-index-out-of-range` | `string/string-index-out-of-range` (independent: nonzero exit) |
| `arrays-strings/compile-checks/string-byte-index-compiles` | `string/compile-checks/string-byte-index-compiles` |
| `perf-map/fallback_1_fallback_1` | `perf-map/map-updates` / missing-key fallback |
| `perf-map/fused_1_fused_1` | `perf-map/map-updates` / fused updates |
| `perf-map/negative_1_negative_1` | `perf-map/map-updates` / signed-zero keys |
| `arrays-strings/string-methods` | `string` / character access, comparisons, padding, templates, and trimming |
| `arrays-strings/string-for-of-snapshot` | `string` / iteration |
| `types` checked numeric fixtures | `types/checked-numeric-operations` / one labeled output block per old fixture |
| `data` Buffer construction and view fixtures | `data` project / `methods/buffer/*` checks (incl. former `buffer-views` modules) |
| `data` ambient-buffer-api, blob-parts, buffer-allocation-and-encoding, buffer-copy-views-and-owned-inputs, collection-integer-widths, collection-operations, concurrent-map-operations, file-handle-streams, file-metadata-and-content, filesystem-read-after-probe-drain, filesystem-stream-aliases, hash-input-representations, hash-integer-widths, map-key-integer-widths, map-keys-and-values, set-membership-and-iteration | `data` project / corresponding `methods/{buffer,collections,files}/*` checks (`map-keys-and-values` is inlined in `main.cp3`: its `Map<string, Point>` forEach fails lowering in an imported module; its named-callback sum blocks use inline arrows — grouped lowering loses const-arrow capture mutations) |
| `stdlib/parse/parse-integers` and `parse-floating-point` | `stdlib/parse/numeric-parsing` |
| `async/abort-controller-and-signals`, `async/async-arrow-expressions`, `async/await-in-spread-arguments`, `async/await-on-functions-and-methods`, `async/promise-race-order-and-rejection`, `async/shadowed-promise-continuations`, `async/timers-and-shadowed-sleep` | `async` project / `methods/<same-name>` async checks (detached work is flushed with a final `await sleep(...)` inside the check, preserving each block's output) |
| `async/unhandled-rejection-exit-code`, `async/unhandled-rejection-terminates-process` (byte-identical pair) | `errors/async/<same-name>` (nonzero exit; lives with the diagnostics) |
| `classes/class-construction-and-abstract-methods`, `class-fields-and-linked-instances`, `class-values-and-object-literals`, `constructor-order-and-reference-identity`, `instanceof-and-class-parameters`, `methods-and-accessors`, `weak-class-references` | `classes` grouped project / corresponding `methods/*` check |
| `classes/abstract-dispatch-and-accessors`, `class-inheritance`, `class-interface-conformance` | `classes` grouped project / `abstract-dispatch`, `inheritance`, `interface-conformance` checks |

The three former independent class fixtures now run inside the `classes` project:
`member-access-and-visibility` and `static-members-and-initialization` are inlined in
`main.cp3` (importing them as modules fails on this compiler: the per-class `cp3_ts`
overload hides the generic ones, and static blocks re-run once per module), and
`optional-fields-and-static-state` is `methods/optional-fields-and-static-state.cp3`.
Two documented compiler-bug workarounds in that module: the anonymous-object return
type is spelled with a named `MakeBoxResult` interface and the spread literal uses
explicit fields (CP3401 in grouped programs; both pass standalone), and the `Stats`
static block is guarded so the per-module static re-run is idempotent (the inlined
static-members block is guarded the same way). Classes appearing in more than one
former fixture are renamed (`CounterMember`, `CounterOptional`, `CounterStatic`);
expected stdout blocks are unchanged under their labels.
