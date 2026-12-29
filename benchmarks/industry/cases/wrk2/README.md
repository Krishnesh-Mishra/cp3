# wrk2: local HTTP/1.1 tail latency

This is a repeatable local HTTP test using [upstream wrk2][upstream], not a
maximum-throughput or public ranking result. It uses the real CP3 network
standard-library server and, as peers, Go `net/http` and Node `node:http`.
Each local process listens on `127.0.0.1` and returns the same HTTP status,
media type and exact payload. No external services, reverse proxy, TLS or
database are involved. The runner accepts no target URL.

| Request | Status | Body (no trailing newline) |
|---|---:|---|
| `GET /healthz` | 200 | `ok` |
| `GET /plaintext` | 200 | `hello, world!` |
| `GET /unknown` | 404 | `not found` |

The timed request is `GET /plaintext` with HTTP keep-alive. The Lua response
oracle checks every response's status, media type and complete body and
counts the checks against wrk2's total. Startup, route/404 checks, and a
post-run health check are separate. The same oracle is applied to all
peers. The Go server is limited to one execution thread (`GOMAXPROCS=1`);
the CP3 server uses its standard single event loop; Node runs one process.
## Portable fixed-rate comparison

Run the local Python driver on Windows or Linux with CP3, C++, Go, Node and Python installed.

```sh
./cp3dev bench industry -- wrk2 --portable --cp3c path/to/cp3c --cp3-root . --out /path/to/new/wrk-portable
```

This profile leaves the peer runtimes at their default thread counts, rotates the starting entry across three rounds and rejects dropped arrivals or invalid responses. It runs the five implementations in `plain/` and checks every response. It measures scheduling-to-response latency for a fixed offered load and records the results separately from upstream wrk2.

## Run upstream wrk2 on Linux

Prerequisites: shell, C compiler, GNU make/coreutils, OpenSSL development
headers, curl, Python 3.12+, the CP3 compiler, and optionally Go and Node.
Use a fresh working directory **outside** your checkout for all build and
result files. `CASE` below is the absolute path to this directory in the
checkout, and `OUT` is a new external directory.

```bash
mkdir "$OUT"
./cp3dev tool setup-wrk2 -- "$OUT/wrk2-build"
WRK="$OUT/wrk2-build/wrk2-44a94c17d8e6a0bac8559b53da76848e430cb7a7/wrk"
WRK_SHA=$(sha256sum "$WRK" | cut -d' ' -f1)
cp -R "$CASE/plain/cp3" "$OUT/cp3"
(cd "$OUT/cp3" && cp3c build src/index.cp3 --release)
GO111MODULE=off go build -o "$OUT/go-server" "$CASE/plain/go/main.go"

./cp3dev bench industry -- wrk2 --wrk2 "$WRK" --wrk2-sha256 "$WRK_SHA" \
  --server cp3 --program "$OUT/cp3/.cp3/out/index" --out "$OUT/run-cp3"
./cp3dev bench industry -- wrk2 --wrk2 "$WRK" --wrk2-sha256 "$WRK_SHA" \
  --server go --program "$OUT/go-server" --out "$OUT/run-go"
./cp3dev bench industry -- wrk2 --wrk2 "$WRK" --wrk2-sha256 "$WRK_SHA" \
  --server node --out "$OUT/run-node"
```

Record `cp3c --version`, `go version`, `node --version`, CPU/OS and
compiler flags when comparing replicates. Do not run the peers concurrently.
Default workload is 500 total offered requests/sec, two client threads and 16
connections. A separate 15-second server warm-up precedes 35 seconds of
measurement. wrk2 also calibrates its load generator at the start of each
invocation. Warm-up results are not merged into the measured histogram.
The runner rejects transport, status, and response-oracle errors; deviation
of achieved from offered rate beyond 5%; incomplete calibration; or fewer
than 10,000 corrected latency samples. Each case has a 600-second hard outer
budget with shorter child deadlines. Timeout/error outputs are not results.
Use `receipt.json` and both raw stdout/stderr files as the evidence.

P99 and P99.9 come from wrk2's **Recorded Latency** HdrHistogram with
`--rate` and `--latency`, not its optional uncorrected histogram. It
measures from the scheduled send time, so delayed sends contribute to
observed latency instead of vanishing from the tail. Valid results are
end-to-end on this host at this specific fixed load, not server service
time. Client and server share the host, and wrk2 documents about 1 ms
scheduling granularity. P99.9 is sensitive to sample size, VM scheduling,
and client instrumentation. Report replicate variation, and do not convert
500 RPS into a claim about maximum throughput or performance ranking.

## Upstream source and licensing

The helper fetches official wrk2 commit
`44a94c17d8e6a0bac8559b53da76848e430cb7a7`, pinned archive SHA-256
`40fb577303ae83bfc211855880696b6e14daf1eaea2a684fe8cf2252c735b47e`.
It verifies the original [Apache-2.0 license][license] and [NOTICE][notice],
including notices for upstream dependencies. No third-party source, binary,
or third-party assets are vendored into CP3. This revision's CLI reports
`wrk 4.0.0`; the commit and client SHA distinguish it from stock wrk.
On binutils versions that expose a truncated LuaJIT bytecode symbol, the
helper packages the identical bundled bytecode using the host C compiler
and relinks, without patching wrk2 or its measurement logic.

[upstream]: https://github.com/giltene/wrk2/tree/44a94c17d8e6a0bac8559b53da76848e430cb7a7
[license]: https://github.com/giltene/wrk2/blob/44a94c17d8e6a0bac8559b53da76848e430cb7a7/LICENSE
[notice]: https://github.com/giltene/wrk2/blob/44a94c17d8e6a0bac8559b53da76848e430cb7a7/NOTICE
