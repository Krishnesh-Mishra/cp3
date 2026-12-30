"""Expected output from the independent network checks."""

def exact(*fields: str):
    def check(got: list[str]):
        return tuple(got) == tuple(fields), "|".join(fields)
    return check


def rejected_with(substring: str):
    def check(got: list[str]):
        joined = "|".join(got)
        return (len(got) >= 2 and got[0] == "rejected" and substring in joined,
                f"rejected with message containing {substring!r}")
    return check


def one_of(*options: tuple):
    def check(got: list[str]):
        pair = tuple(got)
        expected = " or ".join("|".join(option) for option in options)
        return pair in options, expected
    return check


# phase A: python referee -> cp3 fetch
PHASE_A_SPEC = {
    "A1": ("fetch 200: status/ok/text/statusText", exact("200", "true", "ok-body", "OK")),
    "A2": ("fetch 404: status/ok/text/statusText", exact("404", "false", "not found", "Not Found")),
    "A3": ("POST body echoes as method|path|body", exact("200", "POST", "/echo", "alpha")),
    "A4": ("PUT body and query echo", exact("200", "PUT", "/echo?x=1", "beta")),
    "A5": ("DELETE without body", exact("200", "DELETE", "/echo", "")),
    "A6": ("query string passes through untouched", exact("200", "GET", "/echo?x=1&y=2", "")),
    "A7": ("timeout rejects with the documented message",
           rejected_with("timed out after 300 ms")),
    "A8": ("connection refused rejects", rejected_with("could not connect")),
    "A9": ("https:// against a closed port rejects deterministically",
           rejected_with("tcp connect failed")),
    "A10": ("redirect behavior (docs silent; recorded)",
            one_of(("302", "redirecting"), ("200", "ok-body"))),
    "A11": ("binary payload via arrayBuffer() as Buffer",
            exact("200", "64", "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"
                               "202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f")),
    "A13": ("Init.headers Map sent + res.headers read",
            exact("200", "yes", "net")),
    "A14": ("json<f64>() typed read", exact("200", "42")),
    "A15": ("json<User>() reified interface read", exact("200", "7", "alice")),
    "A16a": ("json<string>() typed read", exact("200", "hi")),
    "A16b": ("json<bool>() typed read", exact("200", "true")),
    "A17": ("json<T>() shape mismatch rejects catchably",
            rejected_with("JSON payload is not a number")),
}

# phase B: cp3 server -> cp3 fetch
PHASE_B_SPEC = {
    "B1": ("res.text", exact("200", "true", "hello")),
    "B2": ("res.status(201)", exact("201", "created")),
    "B3": ("chained res.status + res.header", exact("202", "chained")),
    "B4": ("chunked res.write + res.end", exact("200", "chunk1chunk2")),
    "B5": ("res.json(7) wire bytes", exact("200", "7")),
    "B6": ("res.json(\"hi\") wire bytes", exact("200", '"hi"')),
    "B7": ("res.json(true) wire bytes", exact("200", "true")),
    "B8": ("req.method + req.path (query stripped)", exact("200", "GET /method")),
    "B9": ("POST route matching", exact("200", "posted")),
    "B10": ("PUT route with :id param matching", exact("200", "putparam")),
    "B11": ("404 fallback", exact("404", "not found")),
    "B12": ("res.send(status) with empty body", exact("203", "")),
    "B13": ("middleware answering a path stops the chain", exact("418", "teapot")),
    "B14": ("server still serving after the whole run", exact("200", "hello")),
    "B15": ("first registered synchronous route, query excluded", exact("201", "seen-1")),
    "B16": ("handler executes again on the next request", exact("201", "seen-2")),
    "B17": ("framed request uses normal dispatch", exact("200", "posted")),
    "B18": ("request-dependent handler observes the parsed path", exact("200", "/read")),
    "B19": ("temporary large body arrives byte-for-byte across retries", exact("200", "true")),
    "B20t": ("synchronous replies preserve default and explicit content types",
             exact("text/plain; charset=utf-8", "live", "application/custom", "value")),
}

# phase G: cp3 server hardening/surface not otherwise covered in-process
# (bodyLimit, cors, static, cookieParser, trustProxy, onError, verbs, Router,
# FormData). AbortSignal is not supported in this build (see README).
PHASE_G_BODY_LIMIT = {
    "SB1": ("bodyLimit: small body passes through to the handler",
            exact("200", "got:tiny")),
    "SB2": ("bodyLimit: oversized body rejected with 413 before the handler",
            exact("413")),
}

PHASE_G_CORS = {
    "SC1": ("cors: preflight answered with the configured origin/methods/headers/credentials",
            exact("204", "https://example.com", "GET,POST", "x-a,x-b", "true")),
    "SC2": ("cors: simple request stamped with allow-origin",
            exact("200", "https://example.com")),
}

PHASE_G_STATIC = {
    "ST1": ("static: file served below the root", exact("200", "static-ok")),
    "ST2": ("static: missing path falls back to 404", exact("404")),
}

PHASE_G_COOKIE_PARSER = {
    "SC3": ("cookieParser: Cookie header parsed into req.cookies",
            exact("abc123")),
}

PHASE_G_TRUST_PROXY = {
    "TP1": ("trustProxy: X-Forwarded-Proto https observed", exact("https")),
    "TP2": ("trustProxy: no forwarded header means http", exact("http")),
}

PHASE_G_ONERROR = {
    "OE1": ("onError: throwing handler routed to the configured handler",
            exact("599", "onerror-caught")),
    "OE2": ("onError: healthy handler unaffected", exact("200", "still ok")),
}

PHASE_G_METHODS = {
    "M1": ("PATCH verb dispatched", exact("200", "PATCH")),
    "M2": ("HEAD verb dispatches and carries response headers", exact("200", "yes")),
    "M3": ("OPTIONS verb dispatched", exact("204")),
}

PHASE_G_ROUTER = {
    "RT1": ("Router: mounted :id param matches", exact("200", "item:42")),
    "RT2": ("Router: second mounted route matches", exact("200", "plain")),
    "RT3": ("Router: path outside the mount prefix 404s", exact("404")),
}

PHASE_G_FORMDATA = {
    "SF1": ("FormData: multipart/form-data encoded body round-trips",
            exact("200", "payload-ok", "multipart")),
}

PHASE_G_ABORT = None  # AbortSignal: not supported in this build (see README)

# phase C: python ws server -> cp3 WebSocket client (exact stdout sequence)
PHASE_C_SEQUENCE = [
    ("C1", "client open event prints", exact("open")),
    ("C2a", "first text echo delivered", exact("echo:hello")),
    ("C2b", "second text echo delivered", exact("echo:again")),
    ("C2c", "server binary frame delivered byte-exact", exact("000102ff62696e")),
    ("C3", "close handshake reports code and reason", exact("1000", "done")),
    ("C5", "message count and closed flag", exact("3", "true")),
]

# phase T: TLS end-to-end. T1/T2/W_T run in-process (cp3 TLS client against
# cp3 TLS server); T3a/T3b drive the cp3 HTTPS server with python urllib
# (independent); T4 drives the cp3 TLS WebSocketServer with a python
# RFC6455-over-TLS client (independent). T2 and T3b require the caller NOT to
# set SSL_CERT_FILE: they pin the fail-closed behavior.
PHASE_T_FETCH = {
    "F_T1": ("fetch https:// resolves against the in-process TLS server",
             exact("200", "tls-ok")),
    "F_T2": ("fetch https:// fail-closed: embedded CA rejects the loopback cert",
             exact("rejected")),
}
PHASE_T_WSS_INPROCESS = {
    "W_T": ("wss:// round trip over the real TLS pump", exact("echo:hello-tls")),
}
PHASE_T_WSS_SEQUENCE = [
    ("D0", "TLS WebSocketServer constructed", exact("ready")),
    ("D1", "connection event", exact("connection")),
    ("D21", "first message delivered", exact("hello")),
    ("D22", "second message delivered", exact("second")),
    ("D23", "TLS binary frame delivered byte-exact", exact("deadbeef")),
    ("D3", "close event with code and reason", exact("1000", "bye")),
    ("D4", "server closed and finished", exact("done")),
]

# phase D: cp3 WebSocketServer -> python ws client (exact stdout sequence)
PHASE_D_SEQUENCE = [
    ("D0", "server constructed", exact("ready")),
    ("D1", "connection event", exact("connection")),
    ("D2a", "first text message", exact("hello")),
    ("D2b", "second text message", exact("second")),
    ("D2c", "client binary frame delivered byte-exact", exact("deadbeef")),
    ("D3", "close event with code and reason", exact("1000", "bye")),
    ("D4", "server closed and finished", exact("done")),
]

SMOKE_EXPECT = [
    ("SM1", "GET /healthz -> 200 ok", exact("200", "ok")),
    ("SM2", "GET / -> 200 health-server ok", exact("200", "health-server ok")),
    ("SM3", "GET /nope -> 404 not found", exact("404", "not found")),
]


# =============================================================================
# plumbing
# =============================================================================
