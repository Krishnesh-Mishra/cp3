# Concurrency fixtures

- `parallel/main.cp3` runs range and capture, reduction, task-result, and imported API checks. Their original output lines appear beneath the corresponding `parallel.*` labels in `output.json`.
- `parallel/parallel-optimization-regressions` exercises compiler optimizations with its original entry point.
- `channels` covers delivery, ordering, error callbacks, and port transfer.
- The flat `*.expect.json` channel cases (`channels/broadcast-channel-delivery`, `channels/message-channel-errors`, `channels/message-channel-fifo`, and `workers/channels/worker-inline-messaging-and-captures`) stay standalone: each relies on its own event-loop drain (and, for `BroadcastChannel`, its channel name) with no other output interleaved, so grouping them into one program could interleave output or leak listeners between cases.
- `shared-state` covers atomics and shared resources.
- `workers` groups cases by lifecycle, channel behavior, module loading, payloads, and request and response. Each worker fixture keeps its own entry point and relative module paths.
- `compile-checks` checks that a valid worker declaration type-checks.
