---
title: "Network"
---
Benchmark cases in the `network` category. See `../README.md` and `../../README.md`.

The Python runner builds the servers, checks their contracts, measures sequential
HTTP latency, samples memory, and aggregates trials. k6 generates concurrent
HTTP and WebSocket traffic. Install k6 on PATH, set `K6_PATH`, or place the
binary under `build/tools/k6/` in the repository. A dedicated Go driver holds
10,000 sockets open for the keep-alive case while querying `/count`. The
runner builds it with `go`.

HTTP and WebSocket throughput use a fixed duration and virtual-user count. The
runner multiplies `--concurrency` by `--clients` for the multicore HTTP case and
by `--single-clients` for the other HTTP and WebSocket cases. For example:

```powershell
python benchmarks/custom/runner/run_suite.py --only health-server,health-server-multi --reps 3 --seconds 30 --concurrency 32
```

`latency-rss` keeps its 120-second soak with eight warmed connections.
WebSocket latency uses k6's JavaScript clock with millisecond resolution.
The runner reports the median of per-trial k6 latency percentiles for the
WebSocket and soak cases. Load generator changes affect comparisons with
previous throughput measurements. Under high concurrency, the load generator
and server share CPU when they run on the same machine.

## Cases

- [health-server](./01-health-server.mdx)
- [health-server-multi](./02-health-server-multi.mdx)
- [http-client-concurrent](./03-http-client-concurrent.mdx)
- [json-post-route](./04-json-post-route.mdx)
- [keepalive-connections](./05-keepalive-connections.mdx)
- [large-response](./06-large-response.mdx)
- [latency-rss](./07-latency-rss.mdx)
- [static-files](./08-static-files.mdx)
- [websocket-echo](./09-websocket-echo.mdx)
