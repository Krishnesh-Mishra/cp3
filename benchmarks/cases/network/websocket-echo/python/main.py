"""websocket-echo (python entry) -- standard library only, hand-rolled RFC 6455.

Run:   python main.py [port]        (default 8080)

Contract, identical in every language entry:
  GET /healthz (plain HTTP, no upgrade) -> 200 text/plain "ok"
  GET /ws with Upgrade: websocket + Sec-WebSocket-Key
      -> 101 Switching Protocols (Upgrade: websocket, Connection: Upgrade,
         Sec-WebSocket-Accept: base64(sha1(key + GUID))), then echo frames
  anything else -> 404 text/plain "not found"

Binds 127.0.0.1 only. One thread per connection. Frame handling: parse
FIN/opcode/payload-len (7-bit, 16-bit, 64-bit forms), read the masking key
when masked and unmask, accumulate fragmented messages until FIN, echo one
unmasked frame with the same opcode/payload (minimal length encoding),
ping -> pong with same payload, close -> close with same payload then close.
"""

import base64
import hashlib
import socket
import struct
import sys
import threading

GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
OP_CONT, OP_TEXT, OP_BINARY, OP_CLOSE, OP_PING, OP_PONG = 0x0, 0x1, 0x2, 0x8, 0x9, 0xA

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080


class BufferedSocket:
    """recv() with a pushback buffer and exact reads (leftovers carry over)."""

    def __init__(self, sock):
        self.sock = sock
        self.buf = bytearray()

    def _fill(self):
        chunk = self.sock.recv(65536)
        if not chunk:
            raise EOFError("connection closed")
        self.buf.extend(chunk)

    def read_exact(self, count):
        while len(self.buf) < count:
            self._fill()
        head = bytes(self.buf[:count])
        del self.buf[:count]
        return head

    def read_until(self, marker, limit=65536):
        while marker not in self.buf:
            if len(self.buf) > limit:
                raise ValueError("header block over limit")
            self._fill()
        index = self.buf.index(marker) + len(marker)
        head = bytes(self.buf[:index])
        del self.buf[:index]
        return head


def compute_accept(key):
    digest = hashlib.sha1((key + GUID).encode("ascii")).digest()
    return base64.b64encode(digest).decode("ascii")


def send_frame(sock, opcode, payload):
    head = bytearray([0x80 | opcode])
    length = len(payload)
    if length < 126:
        head.append(length)
    elif length < 65536:
        head.append(126)
        head.extend(struct.pack(">H", length))
    else:
        head.append(127)
        head.extend(struct.pack(">Q", length))
    sock.sendall(bytes(head) + payload)


def read_frame(buffered):
    """One raw frame: (fin, opcode, unmasked payload)."""
    first, second = buffered.read_exact(2)
    fin = bool(first & 0x80)
    opcode = first & 0x0F
    masked = bool(second & 0x80)
    length = second & 0x7F
    if length == 126:
        length = struct.unpack(">H", buffered.read_exact(2))[0]
    elif length == 127:
        length = struct.unpack(">Q", buffered.read_exact(8))[0]
    key = buffered.read_exact(4) if masked else None
    payload = buffered.read_exact(length)
    if masked:
        payload = bytes(b ^ key[i % 4] for i, b in enumerate(payload))
    return fin, opcode, payload


def echo_loop(sock, buffered):
    frag_opcode = None
    frag_payload = bytearray()
    while True:
        fin, opcode, payload = read_frame(buffered)
        if opcode == OP_CLOSE:
            send_frame(sock, OP_CLOSE, payload)
            return
        if opcode == OP_PING:
            send_frame(sock, OP_PONG, payload)
            continue
        if opcode == OP_PONG:
            continue
        if opcode == OP_CONT:
            frag_payload.extend(payload)
            if not fin:
                continue
            opcode = frag_opcode
            payload = bytes(frag_payload)
            frag_opcode = None
            frag_payload = bytearray()
        elif opcode in (OP_TEXT, OP_BINARY):
            if not fin:
                frag_opcode = opcode
                frag_payload = bytearray(payload)
                continue
        else:
            return
        send_frame(sock, opcode, payload)


def respond(sock, status, reason, body):
    head = (
        f"HTTP/1.1 {status} {reason}\r\n"
        "Content-Type: text/plain\r\n"
        f"Content-Length: {len(body)}\r\n"
        "Connection: close\r\n"
        "\r\n"
    )
    sock.sendall(head.encode("ascii") + body)


def handle(conn):
    try:
        buffered = BufferedSocket(conn)
        try:
            raw_head = buffered.read_until(b"\r\n\r\n")
        except (EOFError, ValueError):
            return
        lines = raw_head.decode("latin-1").split("\r\n")
        parts = lines[0].split(" ")
        method = parts[0] if parts else ""
        path = parts[1] if len(parts) > 1 else ""
        headers = {}
        for line in lines[1:]:
            if ":" in line:
                name, value = line.split(":", 1)
                headers[name.strip().lower()] = value.strip()

        is_ws = (
            method == "GET"
            and path == "/ws"
            and headers.get("upgrade", "").lower() == "websocket"
            and "sec-websocket-key" in headers
        )
        if method == "GET" and path == "/healthz" and not is_ws:
            respond(conn, 200, "OK", b"ok")
        elif is_ws:
            accept = compute_accept(headers["sec-websocket-key"])
            response = (
                "HTTP/1.1 101 Switching Protocols\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                f"Sec-WebSocket-Accept: {accept}\r\n"
                "\r\n"
            )
            conn.sendall(response.encode("ascii"))
            echo_loop(conn, buffered)
        else:
            respond(conn, 404, "Not Found", b"not found")
    except (EOFError, OSError, ValueError):
        pass
    finally:
        try:
            conn.close()
        except OSError:
            pass


def main():
    listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    listener.bind(("127.0.0.1", PORT))
    listener.listen(128)
    print(f"listening on http://127.0.0.1:{PORT}", flush=True)
    while True:
        conn, _ = listener.accept()
        threading.Thread(target=handle, args=(conn,), daemon=True).start()


if __name__ == "__main__":
    main()
