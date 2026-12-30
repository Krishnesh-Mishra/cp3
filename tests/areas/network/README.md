# tests/areas/network - the `std/network` verification suite

Permanent verification harness for the `network` standard module, by project-owner
directive. It proves the documented HTTP/WebSocket/TLS surface over real sockets
with dual verification: every wire-level claim is checked from both ends, with
python (stdlib only) as the independent referee in phases A, C and T and a cp3
program as the independent half in phases B, D, G and T.

Docs oracle: `docs/standard-library/04-imported-std-modules.md`, section
`network`, "Included in beta one" only. Checks are written docs-faithfully; a
check that depends on a known runtime gap is reported as `PENDING SURFACE` with
the observed evidence and is never weakened. The suite currently has no
pending-surface checks.

## Running

The suite (phases A, B, C, D, S, G, T, Z; default cp3c `build/bin/cp3c.exe`):

    python tests/areas/network/run_network.py --cp3c <cp3c> [--only A,B,S,G,T]
           [--json] [--results DIR] [--skip-pending]

Run response compression by itself with `--only Z`. Its two-thread server
listens on 48237 and verifies negotiated encodings, response headers, binary
streaming, and middleware scope.

The benchmark pre-flight smoke (compiles, boots and contract-checks
`benchmarks/custom/cases/network/health-server/cp3`; never times anything; never binds 8080 -
the smoke passes its port to the bench entry through argv):

    python tests/areas/network/run_network.py --cp3c <cp3c> --smoke-bench-server
           [--smoke-port 48209] [--scratch DIR]

The corpus cases for this wave (self-contained run cases, ports 48105-48114):

    python tests/runner/test_suite.py --area executions -- --filter executions/network

Exit codes: `0` only when every executed check passes; `1` when any check
failed or is `PENDING SURFACE`; `2` for usage errors (missing cp3c, unknown
phase, `--smoke-port 8080`). `--skip-pending` marks any known runtime-gap check
`SKIPPED` instead of running it; nothing is counted as a failure.
`--json` prints one machine-readable document instead of the human output.
Per-check timeout defaults to 120 s, hard overall bound 300 s, whole-suite target
~90 s (cold fixture compilation dominates; warm runs are ~30 s).

## Files

- `run_network.py` + `support/suite.py` - the orchestrator: phases, checkers, port map, smoke
  mode, `--json` / `--results` output (raw logs plus `checks.json` and
  `run.txt` per run).
- `referees/http.py` - phase A python `ThreadingHTTPServer`: fixed statuses,
  echo (method/path/body/headers as JSON), redirect, slow endpoint, binary
  payload, JSON endpoints, and a request log that acts as the independent half
  of phase A (A12).
- `referees/websocket.py` - stdlib RFC 6455 server and client (handshake, frame codec,
  text and binary frames, ping/pong, close codes) used by phases C and D; no
  pip, no downloads.
- `referees/security.py` - phase S probes; each asserts survival of the server
  and a correct response afterwards, plus the per-probe invariant (for example,
  a CRLF-injected header must never appear in a response).
- `fixtures/{client,server}/*.cp3` - the cp3 side: fetch client (A), server owner (B), WebSocket
  client (C), WebSocketServer (D), probe target (S), smoke contract checker.
  Each fixture prints machine-checkable `ID|field|...` lines and exits 0/1.

## Coverage matrix (doc surface -> check -> phase)

### fetch - phase A (python referee on 48201, cp3 fetch client)

| docs surface | check | expected |
| --- | --- | --- |
| `fetch` 2xx: `status`/`ok`/`text()`/`statusText` | A1 | `200|true|ok-body|OK` |
| non-2xx does not throw | A2 | `404|false|not found|Not Found` |
| `fetch(url, {method, body})` POST | A3 | `200|POST|/echo|alpha` |
| PUT body + query untouched | A4 | `200|PUT|/echo?x=1|beta` |
| DELETE without body | A5 | `200|DELETE|/echo|` |
| query string passes through untouched | A6 | `200|GET|/echo?x=1&y=2|` |
| `timeout` (ms) rejects: `timed out after 300 ms` | A7 | rejection with the documented message |
| network-level failure rejects (`could not connect`) | A8 | rejection |
| `https://` against a closed port rejects deterministically | A9 | rejection: `tcp connect failed` |
| redirect behavior (docs silent) | A10 | recorded: `302|redirecting` (no auto-follow) |
| `arrayBuffer()` -> Buffer hex | A11 | 64 bytes `000102...3f` |
| `RequestInit.headers` Map sent, `res.headers` Map read | A13 | `200|yes|net` |
| `json<number>()` typed read | A14 | `200|42` |
| `json<User>()` reified interface read | A15 | `200|7|alice` |
| `json<string>()` / `json<boolean>()` | A16a/b | `200|hi` / `200|true` |
| `json<T>()` shape mismatch rejects catchably | A17 | rejection: `JSON payload is not a number` |
| referee log: every request, bodies, `x-probe`, Host | A12 | independent authority on the wire |

### server - phase B (cp3 createServer on 48204, cp3 fetch client)

| docs surface | check | expected |
| --- | --- | --- |
| `res.text(data)` | B1 | `200|true|hello` |
| `res.status(201)` | B2 | `201|created` |
| chained `res.status(...).header(...)` | B3 | `202|chained` |
| `res.write` + `res.end()` streaming | B4 | `200|chunk1chunk2` |
| `res.json(scalar)` wire bytes | B5-B7 | `7` / `"hi"` / `true` |
| `req.method` + `req.path` (query stripped) | B8 | `200|GET /method` |
| POST route matching | B9 | `200|posted` |
| PUT route with `:id` params | B10 | `200|putparam` |
| 404 fallback | B11 | `404|not found` |
| `res.send(status)` empty body | B12 | `203|` |
| middleware answering stops the chain | B13 | `418|teapot` |
| server alive after the whole run | B14 | `200|hello` |
| synchronous replies, registration order, framed and request-dependent fallbacks | B15–B18 | two fresh replies, POST and path reads |
| large temporary response | B19 | exact content after the handler returns and the socket drains |
| middleware `next()` continues the chain | B15 | `PB1|200|x12` |
| async handler + `req.text()` body echo | B16 | `PB2|200|got:payload` |
| `req.params` / `req.query` / `req.headers` Maps | B17 | `PB3|200|7|1|en|on` |
| `app.delete(route, handler)` | B18 | `PB4|200|deleted` + `PB4b|404|not found` |
| `res.json<T>(payload, status?)` typed payload | B19 | `PB5p|7|alice` |
| unannotated `req.path === literal` | B20 | `PB6|418|teapot` |
| `res.json(payload, status?)` + reified client read | B21 | `PB5a|200|7|alice|application/json; charset=utf-8` + `PB5b|201|9|bob` |

### WebSocket client - phase C (python RFC6455 server on 48205)

| docs surface | check | expected |
| --- | --- | --- |
| `on("open")` | C1 | `open` |
| text echo delivered twice | C2a/b | `echo:hello`, `echo:again` |
| binary frame delivered byte-exact | C2c | `000102ff62696e` (raw bytes) |
| `close(code, reason)` handshake reported | C3 | `1000|done` |
| payload/closed bookkeeping | C5 | `3|true` |
| python-side observations: texts, binary, auto-pong, close | C6 | exact payload list |

### WebSocketServer - phase D (cp3 server on 48206, python RFC6455 client)

| docs surface | check | expected |
| --- | --- | --- |
| server constructed | D0 | `ready` |
| `on("connection")` | D1 | `connection` |
| text messages delivered and echoed | D2a/b | `hello`, `second` |
| client binary frame delivered byte-exact | D2c | `deadbeef` (raw bytes) |
| close event with code/reason | D3 | `1000|bye` |
| server closed cleanly | D4 | `done` |
| python-side observations: echoes, binary echo, pong, close ack | D6 | exact payload list |
| mounted HTTP routes on the WebSocket port | D7 | `200 ready` and `404 not found` for a route added after mounting |

### additional server surface - phase G (cp3 cp3 in-process loopback)

| docs surface | check | expected |
| --- | --- | --- |
| `bodyLimit` (`{bodyLimit: n}`) rejects oversize with 413 | G SB1/SB2 | `200|got:small` / `413` |
| `cors` (`{cors: {...}}`) answers preflight alone | G SC1/SC2 | `204|https://example.com|GET,POST|x-a,x-b|true` / `200|https://example.com` |
| `static` (`{static: dir}`) serves files below the root | G ST1/ST2 | `200|static-ok` / `404` |
| `cookieParser()` fills `req.cookies` | G SC3 | `abc123` (cookie header honored) |
| `trustProxy` (`{trustProxy: true}`) honors `X-Forwarded-Proto` | G TP1/TP2 | `https` / `http` |
| `onError` (`{onError: (err, req, res) => ...}`) replaces the default 500 | G OE1/OE2 | `599|onerror-caught` / `200|still ok` |
| `patch`/`head`/`options` route verbs | G M1/M2/M3 | `200|PATCH` / `200|yes` / `204` |
| `Router` mounted at `/api` with `:id` params | G RT1/RT2/RT3 | `200|item:42` / `200|plain` / `404` |
| `fetch` with a `FormData` body (multipart/form-data) | G SF1 | `200|payload-ok|multipart` |
| ~~`AbortSignal` mid-flight abort~~ | — | **Not supported in this build**: the named-import path (`import { AbortSignal }`, `AbortSignal.timeout(ms)`, `fetch(url, { signal })`) is accepted by sema but has no codegen lowering; it never reaches the runtime. Pinned as a known docs/compiler gap. |

### TLS - phase T (in-process and python-independent-client checks)

| docs surface | check | expected |
| --- | --- | --- |
| `fetch` over `https://` against an in-process `createServer({tls})` | T1 | `200|tls-ok` |
| `fetch` fail-closed: embedded Mozilla CA rejects the loopback cert | T2 | `rejected` |
| `wss://` round trip (WebSocketServer({tls}) + WebSocket client, in-process) | T3 | `echo:hello-tls` |
| `createServer({tls})` serves HTTPS; python urllib gets 200/ok over verified TLS | T4a | `200 ok` |
| python urllib without the CA rejects the self-signed cert | T4b | `CERTIFICATE_VERIFY_FAILED` |
| `WebSocketServer({port, tls})` serves wss; python RFC6455-over-TLS client | T5 | echoes/binary/pong/close 1000 |

### security - phase S (python probes against cp3 server on 48207)

| probe | check | assertion |
| --- | --- | --- |
| malformed JSON body | S1 | survives, still serves (the echo route does not parse JSON bodies) |
| oversized 1 MiB body | S2 | survives, echoes length |
| short Content-Length then close | S3 | connection closed, server survives |
| negative Content-Length | S4 | observed `400` (docs silent), server survives |
| duplicate Content-Length | S5 | observed `400` (docs silent), server survives |
| CRLF header/path injection | S6 | no injected marker in any response, server survives |
| path traversal / middleware bypass | S7 | `/private` exact match only, traversal stays 404, server survives |
| small-scale concurrency | S8 | 8 workers x 5 requests, 0 failures |
| 500 isolation under real sockets | S9 | throwing handler -> 500 for that request only, server survives |
| unregistered method | S10 | observed `404` (docs silent), server survives |

### corpus run cases (tests/areas/executions/cases/network, ports 48105-48114; former v0-3-2 fixture names below)

| case | port | covers |
| --- | --- | --- |
| `network_suite_route_params` | 48105 | `:id` params, over-path miss |
| `network_suite_query_string` | 48106 | query parsing, absent query |
| `network_suite_status_header` | 48107 | `res.status`, `res.header` roundtrip via `res.headers.get` |
| `network_suite_streamed_response` | 48108 | `res.write` + `end()` repeatability |
| `network_suite_json_scalar` | 48109 | `res.json` scalar wire bytes read back as text |
| `network_suite_post_put_routes` | 48110 | POST/PUT routes, wrong-method fallback |
| `network_suite_middleware_auth` | 48111 | auth-stop middleware + Map header in |
| `network_suite_request_bodies` | 48112 | `req.text()` echo through an async handler |
| `network_suite_params_query_headers` | 48113 | params/query/headers Maps in one request |
| `network_suite_json_typed_roundtrip` | 48114 | interface read via `json<User>`, untyped `res.json` writes |

## Port map

| port | owner |
| --- | --- |
| 48105-48114 | corpus run cases above (48105 upward, one per case) |
| 48201 | phase A python HTTP referee |
| 48202 | phase A connection-refused probe (intentionally closed) |
| 48204 | phase B cp3 `createServer` |
| 48205 | phase C python RFC6455 server |
| 48206 | phase D cp3 `WebSocketServer` |
| 48207 | phase S cp3 probe target |
| 48209 | `--smoke-bench-server` |
| 48216-48221 | phase B new-surface fixtures (one per fixture, see the port table in `support/suite.py`) |
| 48226 | phase G `body-size-limit.cp3` |
| 48227 | phase G `cors.cp3` |
| 48228 | phase G `static-files.cp3` |
| 48229 | phase G `cookie-parser.cp3` |
| 48230 | phase G `trusted-proxy.cp3` |
| 48231 | phase G `error-handler.cp3` |
| 48232 | phase G `http-methods.cp3` |
| 48233 | phase G `router.cp3` |
| 48234 | phase G `fetch-form-data.cp3` |
| 48235 | phase T `https-server.cp3` (python urllib -> cp3 HTTPS) |
| 48236 | phase T `secure-websocket-echo-server.cp3` (python RFC6455-over-TLS client) |
| 48208-48210 | phase T in-process TLS fetch/wss fixtures |

The rest of 48201-48299 is reserved but unused. The suite never binds 8080
(benchmarks) and never 48101-48104 (the pre-existing stdlib/network cases).
48220 is shared by `exact-path-matching.cp3` and `typed-json-payload.cp3`;
fixture runs are sequential, so the port is never bound twice at once.

## Pending surface and open findings

`PENDING SURFACE` means the check is written to the docs and the observed
behavior is recorded with the runtime evidence. When the underlying gap is
fixed, the check flips to `PASS` without edits.

- B16 async handlers + `req.text()` and B19 `res.json<User>(payload)` now run
  as ordinary checks: the async-arrow and typed-JSON-payload lowerings are
  implemented. The untyped payload form is still covered by B21.
- B20 finding F3 is fixed: an unannotated `req.path === "/teapot"` used to
  lower to the constant-false comma expression
  `cp3_truthy(((req).path, std::string("/teapot"), false))`. Codegen now
  resolves the documented `req.method` / `req.path` fields to `string`, so
  `tests/areas/network/cases/http/exact-path-matching.cp3` answers 418 and the check
  runs as an ordinary regression.
- F1 (top-level await rejection with a live listener): an unhandled
  `await res.json<number>()` mismatch against an object payload makes the
  process print `cp3: error: unhandled promise rejection: std/network: JSON
  payload is not a number` and exit 1 only when the event loop has no listener
  left (server closed); with the server still listening the process serves on
  silently and never reports. Caught mismatches work (A17, and a caught
  mismatch probes `U1|caught|...` plus `U2|done`).
- F2 (message listener typing): the documented `(data: string | Buffer)` slot
  is registered as `std::string` for body lowering regardless of the user's
  annotation. `(data: Buffer)` is honored in the generated C++ signature and
  does receive binary frames, but Buffer-only members inside the body
  (`data.toString("hex")`) were refused by the retired placeholder diagnostic
  at the time this check was written. The suite works around it with the
  unannotated slot plus `Buffer.from(msg)` (still byte-exact, C2c/D2c).

## Now covered (TLS landed in v0.2)

Balanced against the original scope: TLS is no longer "out of scope". Phase T
covers `fetch` over `https://` (resolve against in-process `createServer({tls})`
and fail-closed against the embedded Mozilla CA), `wss://` in-process round
trips, a python urllib check against the cp3 HTTPS server, and a python
RFC6455-over-TLS client against the cp3 `WebSocketServer({tls})`. The network
row links the TLS TU from sema/import knowledge
(`fetch(`/`WebSocket`/`makeTlsOptions(` markers), never from user-source
scanning. The embedded Mozilla CA bundle needs no filesystem at runtime;
`SSL_CERT_FILE` overrides it. A `wss://` target whose server presents a cert
the embedded CA (or the override) does not trust rejects with `CERT_UNTRUSTED`.

## Deliberately not covered (docs "Explicitly out of scope for beta one")

Regex path matching, server-side template engines, `multipart/form-data`
upload parsing (body-side `FormData` encoding for `fetch` IS covered, phase G),
response compression. Also not covered:

- `req.body` ReadStream consumption (server-side upload streaming): the
  documented consumer surface needs the request-body stream, which is not
  lowered yet; S2 covers the 1 MiB-body survival half only.
- Auto-following redirects: docs are silent; A10 records the observed
  non-following behavior instead of asserting one.
- Status codes where docs are silent (S4, S5, S10): recorded observations,
  asserted only for survival, isolation and no-injection.
- Router nesting beyond one mount level; regex route patterns.

## Notes

- Python 3, stdlib only. No pip, no downloads, ever.
- The suite and the corpus cases must never bind 8080 or 48101-48104.
- `--results DIR` writes `logs/*.txt` (raw fixture/server output),
  `checks.json` (machine summary) and `run.txt` (human transcript) per run.
- Cold runs pay a full fixture recompile (roughly 30-60 s); after a rebuild the
  first run refills the toolchain cache. The 90 s target holds cold.
