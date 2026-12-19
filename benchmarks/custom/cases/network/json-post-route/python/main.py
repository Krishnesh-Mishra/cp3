"""json-post-route (python entry) -- standard library only (http.server).

Run:   python main.py [port]        (default 8080)

Contract, identical in every language entry:
  GET /healthz -> 200 text/plain "ok"
  POST /echo {"name":"<s>","score":<int>,"ok":<bool>}
    -> 200 application/json {"name":"<s>","score":<score+1>,"ok":<bool>}
    -> 400 text/plain "bad request" (missing / wrong-typed field)
  anything else -> 404 text/plain "not found"

Binds 127.0.0.1 only. ThreadingHTTPServer so requests are not serialized the
way the plain single-threaded HTTPServer would serialize them. The JSON body
is scanned by hand (no JSON library): "name" is a string without escapes,
"score" an integer, "ok" true/false.
"""

import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080


class Parsed:
    __slots__ = ("name", "score", "ok", "valid")

    def __init__(self):
        self.name = ""
        self.score = 0
        self.ok = False
        self.valid = False


def skip_spaces(body, i):
    while i < len(body) and body[i] in " \t\r\n":
        i += 1
    return i


def parse_string(body, i):
    if i >= len(body) or body[i] != '"':
        return "", i, False
    i += 1
    start = i
    while i < len(body) and body[i] != '"':
        if body[i] == "\\":
            return "", i, False
        i += 1
    if i >= len(body):
        return "", i, False
    return body[start:i], i + 1, True


def parse_int(body, i):
    sign = 1
    if i < len(body) and body[i] == "-":
        sign = -1
        i += 1
    value = 0
    digits = 0
    while i < len(body) and "0" <= body[i] <= "9":
        value = value * 10 + (ord(body[i]) - 48)
        digits += 1
        i += 1
    if digits == 0:
        return 0, i, False
    return sign * value, i, True


def parse_bool(body, i):
    if body.startswith("true", i):
        return True, i + 4, True
    if body.startswith("false", i):
        return False, i + 5, True
    return False, i, False


def skip_value(body, i):
    if i < len(body) and body[i] == '"':
        _value, i, ok = parse_string(body, i)
        return i, ok
    if body.startswith("true", i):
        return i + 4, True
    if body.startswith("false", i):
        return i + 5, True
    if body.startswith("null", i):
        return i + 4, True
    n = 0
    while i < len(body) and body[i] in "-0123456789.eE+":
        i += 1
        n += 1
    return i, n > 0


def parse_body(body):
    result = Parsed()
    seen_name = False
    seen_score = False
    seen_ok = False
    i = skip_spaces(body, 0)
    if i >= len(body) or body[i] != "{":
        return result
    i += 1
    i = skip_spaces(body, i)
    if i < len(body) and body[i] == "}":
        i += 1
        i = skip_spaces(body, i)
        if i != len(body):
            return result
        return result  # {} -- every field is missing, so invalid
    while True:
        i = skip_spaces(body, i)
        key, i, ok = parse_string(body, i)
        if not ok:
            return result
        i = skip_spaces(body, i)
        if i >= len(body) or body[i] != ":":
            return result
        i = skip_spaces(body, i + 1)
        if key == "name":
            value, i, ok = parse_string(body, i)
            if not ok:
                return result
            result.name = value
            seen_name = True
        elif key == "score":
            value, i, ok = parse_int(body, i)
            if not ok:
                return result
            result.score = value
            seen_score = True
        elif key == "ok":
            value, i, ok = parse_bool(body, i)
            if not ok:
                return result
            result.ok = value
            seen_ok = True
        else:
            i, ok = skip_value(body, i)
            if not ok:
                return result
        i = skip_spaces(body, i)
        if i < len(body) and body[i] == ",":
            i += 1
            continue
        if i < len(body) and body[i] == "}":
            i += 1
            break
        return result
    i = skip_spaces(body, i)
    if i != len(body):
        return result
    result.valid = seen_name and seen_score and seen_ok
    return result


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def respond(self, status, content_type, text):
        body = text.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def handle_request(self):
        try:
            length = int(self.headers.get("Content-Length") or 0)
        except ValueError:
            length = 0
        raw = self.rfile.read(length) if length > 0 else b""
        try:
            body = raw.decode("utf-8")
        except UnicodeDecodeError:
            body = ""
        path = self.path.split("?", 1)[0]
        if self.command == "GET" and path == "/healthz":
            self.respond(200, "text/plain", "ok")
        elif self.command == "POST" and path == "/echo":
            parsed = parse_body(body)
            if parsed.valid:
                out = (
                    '{"name":"' + parsed.name + '","score":' + str(parsed.score + 1)
                    + ',"ok":' + ("true" if parsed.ok else "false") + "}"
                )
                self.respond(200, "application/json", out)
            else:
                self.respond(400, "text/plain", "bad request")
        else:
            self.respond(404, "text/plain", "not found")

    do_GET = handle_request
    do_POST = handle_request
    do_PUT = handle_request
    do_DELETE = handle_request
    do_PATCH = handle_request
    do_HEAD = handle_request
    do_OPTIONS = handle_request

    def log_message(self, format, *args):
        pass  # keep the console quiet; the bench does the talking


if __name__ == "__main__":
    server = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print(f"listening on http://127.0.0.1:{PORT}", flush=True)
    server.serve_forever()
