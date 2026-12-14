"""Check reuse, stale keep-alive retry and response boundaries on loopback."""
import argparse
import http.server
from pathlib import Path
import subprocess
import tempfile
import threading


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self):
        self.server.requests.append((self.path, self.client_address))
        body = self.path[1:].encode()
        packet = b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % len(body) + body
        if self.path == "/extra":
            packet += b"HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nwrong"
        self.wfile.write(packet)
        if self.path == "/stale":
            self.close_connection = True


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cp3c", type=Path, required=True)
    args = parser.parse_args()
    paths = ["first", "stale", "extra", "last"]
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        server.requests = []
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            with tempfile.TemporaryDirectory() as folder:
                source = Path(folder) / "pool.cp3"
                source.write_text(
                    'import console from "std/console";\n'
                    'import { fetch } from "std/network";\n' +
                    "".join(
                        f'const r{i} = await fetch("http://127.0.0.1:{server.server_port}/{name}");\n'
                        f'console.log(await r{i}.text());\n'
                        for i, name in enumerate(paths)
                    ), encoding="utf-8")
                output = subprocess.check_output(
                    [args.cp3c.resolve(), "run", source], cwd=folder, text=True, timeout=300)
                assert output.splitlines() == paths, output
                assert [x[0] for x in server.requests] == ["/" + p for p in paths], server.requests
                peers = [x[1] for x in server.requests]
                assert peers[0] == peers[1] and peers[1] != peers[2] != peers[3], peers
                print("PASS: keep-alive, stale retry, extra bytes discarded")
        finally:
            server.shutdown()


if __name__ == "__main__":
    main()
