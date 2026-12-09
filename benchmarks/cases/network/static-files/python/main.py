"""static-files (python entry) -- standard library only.

Run:   python main.py [port]        (default 8080)

The file table is generated in memory at startup (the documented adaptation:
generated content instead of disk files, so every language serves
byte-identical bodies).

Contract, identical in every language entry:
  GET /healthz          -> 200 text/plain "ok"
  GET /static/hello.txt -> 200 text/plain "hello from static\\n" (18 bytes)
  GET /static/data.bin  -> 200 application/octet-stream, 65536 bytes,
                           b[i] = (i * 31 + 7) % 256 for i in 0..65535
  anything else (unknown path, unknown /static/ name, any path containing
  "..", non-GET methods) -> 404 text/plain "not found". No directory
  listing.

Binds 127.0.0.1 only. ThreadingHTTPServer so requests are not serialized the
way the plain single-threaded HTTPServer would serialize them. The raw
request path is routed on (query removed); BaseHTTPRequestHandler does not
normalize ".." segments away, so the traversal check below sees them.
"""

import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080

# In-memory file table, built identically in every entry.
HELLO = b"hello from static\n"
DATA_BIN = bytes((i * 31 + 7) % 256 for i in range(65536))
OK = b"ok"
NOT_FOUND = b"not found"


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def _handle(self):
        # Consume any request body so a following request on this
        # keep-alive connection parses cleanly.
        length = self.headers.get("Content-Length")
        if length is not None:
            try:
                remaining = int(length)
            except ValueError:
                remaining = 0
            while remaining > 0:
                chunk = self.rfile.read(min(remaining, 65536))
                if not chunk:
                    break
                remaining -= len(chunk)

        path = self.path.split("?", 1)[0]
        status, content_type, body = 404, "text/plain", NOT_FOUND
        if ".." not in path and self.command == "GET":
            if path == "/healthz":
                status, body = 200, OK
            elif path == "/static/hello.txt":
                status, body = 200, HELLO
            elif path == "/static/data.bin":
                status, content_type, body = 200, "application/octet-stream", DATA_BIN

        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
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
