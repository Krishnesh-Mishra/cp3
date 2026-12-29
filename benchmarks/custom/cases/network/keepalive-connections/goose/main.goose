// keepalive-connections (goose entry) -- FAILED: goose has no networking
// module.
//
// Checked 2026-12-09 against the vendored stdlib in
// scripts/benchmarks/custom/goose/stdlib (base64, binary, csv, dictionary,
// exception, json, math, os, regex, std, vec): there is no
// http/socket/tcp/listen surface at all. os.goose covers files, std
// streams, args, env, time and entropy only. `import net;` fails with
// "cannot find the module net" (exact diagnostic in ../README.md).
//
// The code below is the most natural attempt: a server loop written
// against the net module this language would need -- accept a
// connection, increment the shared open-connection count, then loop
// reading sequential requests on that connection (HTTP/1.1 keep-alive)
// until the peer closes, decrementing the count when it does. It does
// not compile, and no fake server is substituted for the missing
// module. See ../README.md.
//
// Contract it implements if the module existed:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /count    -> 200 text/plain "<currently open client connections>"
//   anything else -> 404 text/plain "not found"
//   (Content-Length on every response; binds 127.0.0.1:argv[1], else 8080)

import std;
import os;
import net;

var open_connections: i64 = 0;

fn serve(conn: net.Conn) {
    open_connections++;
    loop {
        var request = net.read_request(conn);
        if request.method == "GET" && request.path == "/healthz" {
            net.respond(conn, net.text_response(200, "ok"));
        } else if request.method == "GET" && request.path == "/count" {
            var out: u8[>..] = [];
            format(out, open_connections);
            net.respond(conn, net.text_response(200, out[..]));
        } else {
            net.respond(conn, net.text_response(404, "not found"));
        }
        if !request.keep_alive {
            break;
        }
    }
    open_connections--;
    net.close(conn);
}

fn main() {
    var port: i64 = 8080;
    let arguments = args();
    if arguments.len > 1 {
        let value, ok = parse_int(arguments[1]);
        if ok { port = value; }
    }

    // The server loop this entry needs a networking module for: bind
    // 127.0.0.1:port, accept connections, and serve each one. No such
    // module exists in the goose stdlib.
    var server = net.listen("127.0.0.1", port);
    print("listening");
    loop {
        var conn = net.accept(server);
        serve(conn);
    }
}
