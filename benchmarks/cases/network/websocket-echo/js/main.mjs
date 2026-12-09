// websocket-echo (js entry) -- Node standard library only (node:http for the
// plain-HTTP routes and the upgrade event; node:crypto SHA-1 as the basic
// auxiliary), hand-rolled RFC 6455 framing on the hijacked socket.
//
// Run: node main.mjs [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz (plain HTTP, no upgrade) -> 200 text/plain "ok"
//   GET /ws with Upgrade: websocket + Sec-WebSocket-Key
//       -> 101 Switching Protocols (Upgrade: websocket, Connection: Upgrade,
//          Sec-WebSocket-Accept: base64(sha1(key + GUID))), then echo frames
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. Frame handling: parse FIN/opcode/payload-len (7-bit,
// 16-bit, 64-bit forms), read the masking key when masked and unmask,
// accumulate fragmented messages until FIN, echo one unmasked frame with
// the same opcode/payload (minimal length encoding), ping -> pong with same
// payload, close -> close with same payload then close.

import http from "node:http";
import { createHash } from "node:crypto";

const GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
const OP_CONT = 0x0;
const OP_TEXT = 0x1;
const OP_BINARY = 0x2;
const OP_CLOSE = 0x8;
const OP_PING = 0x9;
const OP_PONG = 0xa;

const port = Number(process.argv[2] ?? 8080);

function computeAccept(key) {
  return createHash("sha1").update(key + GUID).digest("base64");
}

// Exact-read queue over a socket: bytes after the HTTP upgrade head (the
// `head` chunk Node hands us) and any TCP segmentation carry over.
class SocketReader {
  constructor(socket, initial) {
    this.socket = socket;
    this.buf = initial && initial.length ? Buffer.from(initial) : Buffer.alloc(0);
    this.waiters = [];
    this.ended = false;
    socket.on("data", (chunk) => {
      this.buf = this.buf.length ? Buffer.concat([this.buf, chunk]) : chunk;
      this.pump();
    });
    const finish = () => {
      this.ended = true;
      this.pump();
    };
    socket.on("end", finish);
    socket.on("error", finish);
  }

  pump() {
    while (this.waiters.length > 0) {
      const waiter = this.waiters[0];
      if (this.buf.length >= waiter.n) {
        this.waiters.shift();
        const out = Buffer.from(this.buf.subarray(0, waiter.n));
        this.buf = this.buf.subarray(waiter.n);
        waiter.resolve(out);
      } else if (this.ended) {
        this.waiters.shift();
        waiter.resolve(null);
      } else {
        break;
      }
    }
  }

  readExact(n) {
    if (n === 0) return Promise.resolve(Buffer.alloc(0));
    return new Promise((resolve) => {
      this.waiters.push({ n, resolve });
      this.pump();
    });
  }
}

function sendFrame(socket, opcode, payload) {
  const length = payload.length;
  let head;
  if (length < 126) {
    head = Buffer.from([0x80 | opcode, length]);
  } else if (length < 65536) {
    head = Buffer.alloc(4);
    head[0] = 0x80 | opcode;
    head[1] = 126;
    head.writeUInt16BE(length, 2);
  } else {
    head = Buffer.alloc(10);
    head[0] = 0x80 | opcode;
    head[1] = 127;
    head.writeBigUInt64BE(BigInt(length), 2);
  }
  socket.write(Buffer.concat([head, payload]));
}

async function echoLoop(socket, reader) {
  let fragOpcode = null;
  let fragPayload = Buffer.alloc(0);
  for (;;) {
    const head = await reader.readExact(2);
    if (head === null) return;
    const fin = (head[0] & 0x80) !== 0;
    let opcode = head[0] & 0x0f;
    const masked = (head[1] & 0x80) !== 0;
    let length = head[1] & 0x7f;
    if (length === 126) {
      const ext = await reader.readExact(2);
      if (ext === null) return;
      length = ext.readUInt16BE(0);
    } else if (length === 127) {
      const ext = await reader.readExact(8);
      if (ext === null) return;
      length = Number(ext.readBigUInt64BE(0));
    }
    let maskKey = null;
    if (masked) {
      maskKey = await reader.readExact(4);
      if (maskKey === null) return;
    }
    let payload = await reader.readExact(length);
    if (payload === null) return;
    if (masked) {
      payload = Buffer.from(payload);
      for (let i = 0; i < payload.length; i++) payload[i] ^= maskKey[i % 4];
    }

    if (opcode === OP_CLOSE) {
      sendFrame(socket, OP_CLOSE, payload);
      socket.end();
      return;
    } else if (opcode === OP_PING) {
      sendFrame(socket, OP_PONG, payload);
      continue;
    } else if (opcode === OP_PONG) {
      continue;
    } else if (opcode === OP_CONT) {
      fragPayload = Buffer.concat([fragPayload, payload]);
      if (!fin) continue;
      opcode = fragOpcode;
      payload = fragPayload;
      fragOpcode = null;
      fragPayload = Buffer.alloc(0);
    } else if (opcode === OP_TEXT || opcode === OP_BINARY) {
      if (!fin) {
        fragOpcode = opcode;
        fragPayload = payload;
        continue;
      }
    } else {
      socket.end();
      return;
    }
    sendFrame(socket, opcode, payload);
  }
}

const server = http.createServer((req, res) => {
  if (req.method === "GET" && req.url === "/healthz") {
    res.writeHead(200, { "Content-Type": "text/plain", "Content-Length": 2 });
    res.end("ok");
  } else {
    res.writeHead(404, { "Content-Type": "text/plain", "Content-Length": 9 });
    res.end("not found");
  }
});

server.on("upgrade", (req, socket, head) => {
  const key = req.headers["sec-websocket-key"];
  const isWs =
    req.method === "GET" &&
    req.url === "/ws" &&
    typeof req.headers.upgrade === "string" &&
    req.headers.upgrade.toLowerCase() === "websocket" &&
    typeof key === "string";
  if (!isWs) {
    socket.end(
      "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 9\r\nConnection: close\r\n\r\nnot found",
    );
    return;
  }
  socket.write(
    "HTTP/1.1 101 Switching Protocols\r\n" +
      "Upgrade: websocket\r\n" +
      "Connection: Upgrade\r\n" +
      `Sec-WebSocket-Accept: ${computeAccept(key)}\r\n` +
      "\r\n",
  );
  const reader = new SocketReader(socket, head);
  echoLoop(socket, reader).catch(() => socket.destroy());
});

server.listen(port, "127.0.0.1", () => {
  console.log(`listening on http://127.0.0.1:${port}`);
});
