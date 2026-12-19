"""large-response (python entry) -- standard library only.

Run:   python main.py [port]        (default 8080)

Contract, identical in every language entry:
  GET /healthz  -> 200 text/plain "ok"
  GET /big      -> 200 application/octet-stream, Content-Length 1048576,
                   body bytes b[i] = (i * 31 + 7) % 256 for i in 0..1048575
  anything else -> 404 text/plain "not found"

Binds 127.0.0.1 only. The 1 MiB body is generated once at startup.
ThreadingHTTPServer with HTTP/1.1 so connections stay alive between
requests.
"""

import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080

BODY = bytes((i * 31 + 7) % 256 for i in range(1048576))


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def _handle(self):
        path = self.path.split("?", 1)[0]
        if self.command == "GET" and path == "/healthz":
            status, content_type, body = 200, "text/plain", b"ok"
        elif self.command == "GET" and path == "/big":
            status, content_type, body = 200, "application/octet-stream", BODY
        else:
            status, content_type, body = 404, "text/plain", b"not found"

        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    do_GET = _handle
    do_POST = _handle
    do_PUT = _handle
    do_DELETE = _handle
    do_PATCH = _handle
    do_HEAD = _handle
    do_OPTIONS = _handle

    def log_message(self, format, *args):
        pass  # keep the console quiet; the bench does the talking


if __name__ == "__main__":
    server = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print(f"listening on http://127.0.0.1:{PORT}", flush=True)
    server.serve_forever()
