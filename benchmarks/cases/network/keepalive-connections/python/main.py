"""keepalive-connections (python entry) -- standard library only.

Run:   python main.py [port]        (default 8080)

Contract, identical in every language entry:
  GET /healthz  -> 200 text/plain "ok"
  GET /count    -> 200 text/plain "<currently open client connections>"
  anything else -> 404 text/plain "not found"

Binds 127.0.0.1 only. ThreadingHTTPServer serves every connection on
its own thread and loops over sequential keep-alive requests until the
client closes. The shared counter (guarded by a lock) is incremented
when a connection thread starts (process_request_thread) and
decremented in a finally block after that thread's handle loop ends
and its socket is shut down; a /count response therefore includes its
own connection.
"""

import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080


class Server(ThreadingHTTPServer):
    daemon_threads = True
    # socketserver's default listen backlog is 5; raise it so a client
    # opening thousands of connections at once is not refused while the
    # accept loop drains.
    request_queue_size = 4096

    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.open_count = 0
        self.open_lock = threading.Lock()

    def count(self):
        with self.open_lock:
            return self.open_count

    def process_request_thread(self, request, client_address):
        with self.open_lock:
            self.open_count += 1
        try:
            super().process_request_thread(request, client_address)
        finally:
            with self.open_lock:
                self.open_count -= 1

    def handle_error(self, request, client_address):
        pass  # keep the console quiet; a closed keep-alive socket is not news


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def _handle(self):
        # Consume any request body so the connection can serve the next
        # sequential request cleanly.
        raw_length = self.headers.get("Content-Length")
        if raw_length:
            try:
                remaining = int(raw_length)
            except ValueError:
                remaining = 0
            while remaining > 0:
                data = self.rfile.read(min(remaining, 65536))
                if not data:
                    break
                remaining -= len(data)

        path = urlsplit(self.path).path
        if self.command == "GET" and path == "/healthz":
            status, body = 200, b"ok"
        elif self.command == "GET" and path == "/count":
            status, body = 200, str(self.server.count()).encode("ascii")
        else:
            status, body = 404, b"not found"

        self.send_response(status)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        if not self.close_connection:
            self.send_header("Connection", "keep-alive")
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
    server = Server(("127.0.0.1", PORT), Handler)
    print(f"listening on http://127.0.0.1:{PORT}", flush=True)
    server.serve_forever()
