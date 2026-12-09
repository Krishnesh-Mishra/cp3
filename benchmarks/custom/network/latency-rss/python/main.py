"""latency-rss (python entry) -- standard library only (http.server).

Run:   python main.py [port]        (default 8080)

Contract, identical in every language entry:
  GET /healthz  -> 200 text/plain "ok"
  GET /         -> 200 text/plain "health-server ok"
  anything else -> 404 text/plain "not found"

Binds 127.0.0.1 only. ThreadingHTTPServer so the bench's persistent
connections are served concurrently; HTTP/1.1 keep-alive via an explicit
Content-Length on every response.

Allocation discipline (this benchmark measures steady-state RSS over a
long soak): the three bodies are module-level constants written verbatim
on every request; handlers keep no per-request state and log nothing
(log_message is a no-op). A request body, if present, is read in chunks
and discarded -- never retained; an oversized declared body closes the
connection instead of being buffered.
"""

import socket
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080

BODY_OK = b"ok"
BODY_ROOT = b"health-server ok"
BODY_NOT_FOUND = b"not found"

MAX_DISCARDED_BODY = 65536


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def setup(self):
        super().setup()
        try:
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        except OSError:
            pass

    def _discard_body(self):
        raw = self.headers.get("Content-Length")
        if raw is None:
            return
        try:
            remaining = int(raw)
        except ValueError:
            return
        if remaining < 0:
            return
        if remaining > MAX_DISCARDED_BODY:
            # Never buffer an unbounded body; drop the connection instead.
            self.close_connection = True
            return
        while remaining > 0:
            chunk = self.rfile.read(min(remaining, 8192))
            if not chunk:
                self.close_connection = True
                return
            remaining -= len(chunk)

    def _route(self):
        self._discard_body()
        if self.command == "GET" and self.path == "/healthz":
            status, body = 200, BODY_OK
        elif self.command == "GET" and self.path == "/":
            status, body = 200, BODY_ROOT
        else:
            status, body = 404, BODY_NOT_FOUND

        self.send_response(status)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            # HEAD carries the headers (incl. Content-Length) but no body,
            # per HTTP semantics; writing one would desync the connection.
            self.wfile.write(body)

    # BaseHTTPRequestHandler dispatches to do_<METHOD> and answers 501 for
    # anything unimplemented. Aliasing the standard verbs to _route makes
    # every method take the same contract path (404 unless GET on a route).
    do_GET = _route
    do_POST = _route
    do_PUT = _route
    do_DELETE = _route
    do_HEAD = _route
    do_PATCH = _route
    do_OPTIONS = _route
    do_TRACE = _route

    def __getattr__(self, name):
        # Exotic verbs (e.g. BREW) reach _route too instead of a 501 HTML
        # page, keeping the wire contract identical for any method token.
        if name.startswith("do_"):
            return self._route
        raise AttributeError(name)

    def log_message(self, format, *args):
        pass  # steady-state RSS: no per-request logging, no accumulation


if __name__ == "__main__":
    server = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print(f"listening on http://127.0.0.1:{PORT}", flush=True)
    server.serve_forever()
