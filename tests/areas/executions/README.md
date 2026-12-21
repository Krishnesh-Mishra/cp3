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
| `stdlib/console_event_console_event_unknown_error_console_event_unknown_error` | `stdlib/console/unknown-event` |
| `stdlib/console_on_console_on_computed_event_error_console_on_computed_event_error` | `stdlib/console/computed-event-name` |
| `perf-map/fallback_1_fallback_1` | `perf-map/map-updates` / missing-key fallback |
| `perf-map/fused_1_fused_1` | `perf-map/map-updates` / fused updates |
| `perf-map/negative_1_negative_1` | `perf-map/map-updates` / signed-zero keys |
