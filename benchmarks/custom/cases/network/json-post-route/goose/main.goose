// json-post-route (goose entry) -- FAILED: goose has no networking module.
//
// Checked 2026-12-09 against the vendored stdlib in
// scripts/benchmarks/custom/goose/stdlib (base64, binary, csv, dictionary, exception,
// json, math, os, regex, std, vec): there is no http/socket/tcp/listen
// surface at all. os.goose covers files, std streams, args, env, time and
// entropy only. `import net;` fails with "cannot find the module net".
//
// The code below is the most natural attempt: the same hand-written
// parseBody the other entries use, plus a server loop written against the
// net module this language would need. It does not compile, and no fake
// server is substituted for the missing module. See ../README.md.
//
// Contract it implements if the module existed:
//   GET /healthz -> 200 text/plain "ok"
//   POST /echo {"name":"<s>","score":<int>,"ok":<bool>}
//     -> 200 application/json {"name":"<s>","score":<score+1>,"ok":<bool>}
//     -> 400 text/plain "bad request" (missing / wrong-typed field)
//   anything else -> 404 text/plain "not found"

import std;
import os;
import net;

fn skip_spaces(body: const u8[:], pos: i64&) {
    while pos < body.len && (body[pos] == ' ' || body[pos] == '\t'
            || body[pos] == '\r' || body[pos] == '\n') {
        pos++;
    }
}

fn parse_string_at(body: const u8[:], pos: i64&, out: u8[>..]&) -> bool {
    if pos >= body.len || body[pos] != '"' { return false; }
    pos++;
    while pos < body.len && body[pos] != '"' {
        if body[pos] == '\\' { return false; }
        out.push(body[pos]);
        pos++;
    }
    if pos >= body.len { return false; }
    pos++;
    return true;
}

fn parse_int_at(body: const u8[:], pos: i64&) -> i64, bool {
    var sign: i64 = 1;
    if pos < body.len && body[pos] == '-' {
        sign = -1;
        pos++;
    }
    var value: i64 = 0;
    var digits: i64 = 0;
    while pos < body.len && body[pos] >= '0' && body[pos] <= '9' {
        value = value * 10 + (body[pos] as i64 - 48);
        digits++;
        pos++;
    }
    if digits == 0 { return 0, false; }
    return sign * value, true;
}

fn match_word(body: const u8[:], pos: i64&, word: const u8[:]) -> bool {
    if pos + word.len > body.len { return false; }
    for k in word.len {
        if body[pos + k] != word[k] { return false; }
    }
    pos += word.len;
    return true;
}

fn parse_bool_at(body: const u8[:], pos: i64&) -> bool, bool {
    if match_word(body, pos, "true") { return true, true; }
    if match_word(body, pos, "false") { return false, true; }
    return false, false;
}

fn skip_value_at(body: const u8[:], pos: i64&) -> bool {
    if pos < body.len && body[pos] == '"' {
        var tmp: u8[>..] = [];
        return parse_string_at(body, pos, tmp);
    }
    if match_word(body, pos, "true") { return true; }
    if match_word(body, pos, "false") { return true; }
    if match_word(body, pos, "null") { return true; }
    var n: i64 = 0;
    while pos < body.len && (body[pos] == '-' || (body[pos] >= '0' && body[pos] <= '9')
            || body[pos] == '.' || body[pos] == 'e' || body[pos] == 'E' || body[pos] == '+') {
        pos++;
        n++;
    }
    return n > 0;
}

fn eq_bytes(a: const u8[:], b: const u8[:]) -> bool {
    if a.len != b.len { return false; }
    for k in a.len {
        if a[k] != b[k] { return false; }
    }
    return true;
}

// The same hand-written scan as every other entry: returns the score and
// the ok flag, fills name, and reports valid in the third result.
fn parse_body(body: const u8[:], name: u8[>..]&) -> i64, bool, bool {
    var score: i64 = 0;
    var ok_value: bool = false;
    var seen_name: bool = false;
    var seen_score: bool = false;
    var seen_ok: bool = false;
    var pos: i64 = 0;
    skip_spaces(body, pos);
    if pos >= body.len || body[pos] != '{' { return score, ok_value, false; }
    pos++;
    skip_spaces(body, pos);
    if pos < body.len && body[pos] == '}' { return score, ok_value, false; }
    loop {
        skip_spaces(body, pos);
        var key: u8[>..] = [];
        if !parse_string_at(body, pos, key) { return score, ok_value, false; }
        skip_spaces(body, pos);
        if pos >= body.len || body[pos] != ':' { return score, ok_value, false; }
        pos++;
        skip_spaces(body, pos);
        if eq_bytes(key[..], "name") {
            if !parse_string_at(body, pos, name) { return score, ok_value, false; }
            seen_name = true;
        } else if eq_bytes(key[..], "score") {
            let value, ok = parse_int_at(body, pos);
            if !ok { return score, ok_value, false; }
            score = value;
            seen_score = true;
        } else if eq_bytes(key[..], "ok") {
            let value, ok = parse_bool_at(body, pos);
            if !ok { return score, ok_value, false; }
            ok_value = value;
            seen_ok = true;
        } else {
            if !skip_value_at(body, pos) { return score, ok_value, false; }
        }
        skip_spaces(body, pos);
        if pos < body.len && body[pos] == ',' {
            pos++;
            continue;
        }
        if pos < body.len && body[pos] == '}' {
            pos++;
            break;
        }
        return score, ok_value, false;
    }
    skip_spaces(body, pos);
    if pos != body.len { return score, ok_value, false; }
    return score, ok_value, seen_name && seen_score && seen_ok;
}

fn main() {
    var port: i64 = 8080;
    let arguments = args();
    if arguments.len > 1 {
        let value, ok = parse_int(arguments[1]);
        if ok { port = value; }
    }

    // The server loop this entry needs a networking module for: bind
    // 127.0.0.1:port, read each request (body fully, per Content-Length),
    // route it, and respond. No such module exists in the goose stdlib.
    var server = net.listen("127.0.0.1", port);
    print("listening");
    loop {
        var conn = net.accept(server);
        var request = net.read_request(conn);
        var response = net.text_response(404, "not found");
        if request.method == "GET" && request.path == "/healthz" {
            response = net.text_response(200, "ok");
        } else if request.method == "POST" && request.path == "/echo" {
            var name: u8[>..] = [];
            let score, ok_value, valid = parse_body(request.body, name);
            if valid {
                var out: u8[>..] = [];
                out.append("{\"name\":\"");
                out.append(name[..]);
                out.append("\",\"score\":");
                format_int(out, score + 1, 10, 0, ' ');
                out.append(",\"ok\":");
                out.append(if ok_value { "true" } else { "false" });
                out.append("}");
                response = net.json_response(200, out[..]);
            } else {
                response = net.text_response(400, "bad request");
            }
        }
        net.respond(conn, response);
    }
}
