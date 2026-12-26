# Concurrency fixtures

- `parallel/main.cp3` runs range and capture, reduction, task-result, imported API, and optimization-regression checks. Their original output lines appear beneath the corresponding `parallel.*` labels in `output.json`.
- `channels/main.cp3` runs delivery, ordering, error-callback, and port-transfer checks. Each check flushes its event-loop drain with an awaited sleep so blocks stay intact: `channels.<case>` labels in `output.json`.
- `shared-state/main.cp3` runs atomics checks. Each shared-resource program has its own entry point and service definitions.
- `workers` groups cases by lifecycle, channel behavior, module loading, payloads, and request and response. Each worker fixture keeps its own entry point and relative module paths (worker entry isolation).
- The former `compile-checks/worker-check-valid-file` check lives in `tests/areas/errors/cases/concurrency/worker-check-valid-file`.
