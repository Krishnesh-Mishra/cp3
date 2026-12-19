# Multi-threaded HTTP server

With CP3 installed, start the server with two workers.

```sh
cp3c run src/index.cp3 -- 2
```

Open [http://localhost:8080/healthz](http://localhost:8080/healthz) to check the server. Set `PORT` to use a different port. Without the worker argument, the server uses the logical CPU count.

| File | Purpose |
| --- | --- |
| `src/index.cp3` | Choose the worker count and start the cluster. |
| `src/cluster.cp3` | Create and retain workers and report startup errors. |
| `src/app.cp3` | Define HTTP routes. Each worker runs its own copy. |

`/counter` increments the counter of the worker that handles the request. Use separate connections to see different workers. Press Ctrl+C to stop the server.
