// websocket-echo (goose entry) -- natural attempt.
//
// Written the way a goose networking entry would read if the standard
// library had a socket module (alongside os/base64/binary/...): listen on
// 127.0.0.1:port (argv[1], default 8080), serve GET /healthz as plain
// 200 "ok", answer the /ws upgrade with the RFC 6455 accept key, then run
// the frame loop: unmask client frames, echo one unmasked frame with the
// same opcode/payload (accumulating fragments until FIN), ping -> pong,
// close -> close then hang up; anything else is 404 "not found".
//
// STATUS: FAILED at build time -- the vendored goose standard library
// (scripts/benchmarks/custom/goose/stdlib) ships base64, binary, csv, dictionary,
// exception, json, math, os, regex, std and vec, but no networking module,
// so `import net;` below cannot resolve. See README.md ("Verification
// summary") for the exact diagnostic. Left as the natural attempt rather
// than faked over stdin/files.

import std;
import os;
import net;

fn main() {
    let arguments = args();
    var port: i64 = 8080;
    if arguments.len > 1 {
        let parsed, ok = parse_int(arguments[1]);
        if ok { port = parsed; }
    }

    let listener = net.listen("127.0.0.1", port);
    loop {
        let conn = net.accept(listener);
        serve(conn);
    }
}

fn serve(conn: net.Conn) {
    // Read the request head; route /healthz -> 200 "ok", /ws + upgrade ->
    // 101 + echo loop, everything else -> 404 "not found" (framing as in
    // the header comment above).
    net.close(conn);
}
