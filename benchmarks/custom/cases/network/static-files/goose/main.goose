// static-files (goose entry) -- ATTEMPT, fails to build: see README.md.
//
// The vendored Goose standard library (scripts/benchmarks/custom/goose/stdlib/)
// ships base64, binary, csv, dictionary, exception, json, math, os, regex,
// std and vec -- there is no networking module (no sockets, no HTTP), so
// no Goose HTTP server can be written against the stdlib. This file is the
// natural attempt: build the identical in-memory file table, parse
// argv[1] as the port, route exactly like every other entry, and serve
// with net.serve_http -- the module that does not exist.
//
// Contract (identical in every language entry):
//   GET /healthz          -> 200 text/plain "ok"
//   GET /static/hello.txt -> 200 text/plain "hello from static\n" (18 bytes)
//   GET /static/data.bin  -> 200 application/octet-stream, 65536 bytes,
//                            b[i] = (i * 31 + 7) % 256 for i in 0..65535
//   anything else (unknown path, unknown /static/ name, any path containing
//   "..", non-GET methods) -> 404 text/plain "not found". No directory
//   listing.
//
// Binds 127.0.0.1 only; the port is argv[1] (default 8080).

import std;
import os;
import net;

// In-memory file table, built identically in every entry.
var hello_file: u8[>..] = [];
var data_bin_file: u8[>..] = [];

fn contains_traversal(path: const u8[:]) -> bool {
    var i: i64 = 0;
    while i + 1 < path.len {
        if path[i] == 46 && path[i + 1] == 46 {
            return true;
        }
        i += 1;
    }
    return false;
}

fn route(method: const u8[:], path: const u8[:]) -> i64, const u8[:], const u8[:] {
    if contains_traversal(path) {
        return 404, "text/plain", "not found";
    }
    if method == "GET" {
        if path == "/healthz" {
            return 200, "text/plain", "ok";
        }
        if path == "/static/hello.txt" {
            return 200, "text/plain", hello_file[..];
        }
        if path == "/static/data.bin" {
            return 200, "application/octet-stream", data_bin_file[..];
        }
    }
    return 404, "text/plain", "not found";
}

fn main() {
    for c in "hello from static\n" {
        hello_file.push(c);
    }
    for i in 65536 {
        data_bin_file.push(((i * 31 + 7) % 256) as u8);
    }

    var port: i64 = 8080;
    let arguments = os.args();
    if arguments.len > 1 {
        var parsed: i64 = 0;
        for c in arguments[1] {
            parsed = parsed * 10 + (c as i64) - 48;
        }
        port = parsed;
    }

    net.serve_http("127.0.0.1", port, route);
}
