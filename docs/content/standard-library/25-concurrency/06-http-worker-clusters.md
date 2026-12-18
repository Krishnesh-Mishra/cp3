---
title: "HTTP Worker clusters"
---

A Worker cluster runs one HTTP server per worker on a common listening address. Each server handles its connections on its own event loop. The supervisor chooses the worker count and coordinates startup and shutdown.

## Create a cluster

```sh
cp3c create server-multithreaded myapp
cd myapp
cp3c run src/index.cp3 -- 4
```

The argument selects four workers. Set the `PORT` environment variable to serve a different port. The generated project defaults to port 8080 and uses the system's logical CPU count when you omit the worker count.

| File | Runs | What belongs here |
| --- | --- | --- |
| `src/index.cp3` | Once | Read command-line options and choose a worker count. |
| `src/cluster/index.cp3` | Once | Start workers, retain their handles, and handle worker errors and shutdown. |
| `src/app.cp3` | Once per worker | Create the HTTP server, register routes, and initialize the worker's clients and caches. |

The cluster wrapper's `createServer({ threads: count })` is an application function. Inside the worker, the import from `std/network` supplies the single-loop `createServer()`. If you previously passed a worker count greater than one to `std/network`, move that count to the supervisor and move the server setup to the worker's entry.

## Configure and start the worker server

Each worker calls `app.listen` with the same fixed address and port. If you pass a host, use the same host in every worker. A fixed nonzero port is simplest. The sample's supervisor also handles an ephemeral port by starting the first worker, receiving its resolved port, then starting siblings on that port.

For instance, the following app reports readiness after its listener callback runs. The worker sends its readiness message over the typed channel, and clients send HTTP requests to the common port.

The worker entry uses `Thread` to declare what it receives and sends.

```ts
import { Thread } from "std/concurrency";
import { createServer } from "std/network";

let hits: f64 = 0;

export default (thread: Thread<undefined, string>) => {
  const app = createServer();

  app.get("/counter", (req, res) => {
    hits = hits + 1;
    res.json({ hits: hits });
  });

  app.listen(8080, () => {
    thread.postMessage("ready");
  });
};
```

Keep the worker handles alive while serving. The generated cluster uses a suspended async frame per worker to retain each handle. See [Worker lifetime and retention](./03-workers-lifecycle.md) for the full pattern and how worker paths resolve within imported modules.

## Observe connections and state

Each worker starts with its own `hits`. When several workers receive traffic, clients can see overlapping sequences such as `1, 2, 1`. A single persistent connection stays with its accepting worker, even when it carries many requests. When checking distribution, open independent connections and log which worker handles them. One shared port does not imply equal request counts per worker.

Use per-worker caches when independent copies are appropriate. Put authoritative counters, sessions, or shared application data in an external store if any worker can serve the next request. When a package offers [SharedResource](./04-shared-resource.md), workers can also obtain individual handles to one live resource such as a connection pool.

## Shut down the cluster

The sample lets the process exit after a signal. For a graceful shutdown, give the supervisor's channel a drain command. On receipt, the worker calls `app.close(callback)` on its own server, lets active requests finish, then closes clients or releases shared handles and acknowledges completion. Let the supervisor wait for those acknowledgements up to an application deadline before terminating remaining workers.

See [Create-server configuration](/standard-library/13-network/02-server/07-errors-settings-and-config/02-create-server-configuration.md) for the settings passed to each worker's server.
