// json-post-route (java entry) -- JDK built-in HTTP server
// (com.sun.net.httpserver, jdk.httpserver module), no dependencies.
//
// Build (from the repository root):
//   javac -d <classes-dir> benchmarks/cases/network/json-post-route/java/Main.java
// Run:
//   java -cp "<classes-dir>" Main [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz -> 200 text/plain "ok"
//   POST /echo {"name":"<s>","score":<int>,"ok":<bool>}
//     -> 200 application/json {"name":"<s>","score":<score+1>,"ok":<bool>}
//     -> 400 text/plain "bad request" (missing / wrong-typed field)
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. The JSON body is scanned by hand (no JSON library):
// "name" is a string without escapes, "score" an integer, "ok" true/false.

import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpServer;

import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.Executors;

public final class Main {

    static final class Parsed {
        String name = "";
        long score;
        boolean ok;
        boolean valid;
    }

    // One parser per request body: a cursor over the text plus an error flag.
    static final class Parser {
        private final String s;
        private int i;
        private boolean err;

        Parser(String s) {
            this.s = s;
        }

        void skipSpaces() {
            while (!err && i < s.length()) {
                char c = s.charAt(i);
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                    i++;
                } else {
                    break;
                }
            }
        }

        String parseString() {
            if (err || i >= s.length() || s.charAt(i) != '"') {
                err = true;
                return "";
            }
            i++;
            int start = i;
            while (i < s.length() && s.charAt(i) != '"') {
                if (s.charAt(i) == '\\') {
                    err = true;
                    return "";
                }
                i++;
            }
            if (i >= s.length()) {
                err = true;
                return "";
            }
            String value = s.substring(start, i);
            i++;
            return value;
        }

        long parseInt() {
            long sign = 1;
            if (i < s.length() && s.charAt(i) == '-') {
                sign = -1;
                i++;
            }
            long value = 0;
            int digits = 0;
            while (i < s.length() && s.charAt(i) >= '0' && s.charAt(i) <= '9') {
                value = value * 10 + (s.charAt(i) - '0');
                digits++;
                i++;
            }
            if (digits == 0) {
                err = true;
                return 0;
            }
            return sign * value;
        }

        boolean parseBool() {
            if (s.startsWith("true", i)) {
                i += 4;
                return true;
            }
            if (s.startsWith("false", i)) {
                i += 5;
                return false;
            }
            err = true;
            return false;
        }

        void skipValue() {
            if (err) {
                return;
            }
            if (i < s.length() && s.charAt(i) == '"') {
                parseString();
                return;
            }
            if (s.startsWith("true", i)) {
                i += 4;
                return;
            }
            if (s.startsWith("false", i)) {
                i += 5;
                return;
            }
            if (s.startsWith("null", i)) {
                i += 4;
                return;
            }
            int n = 0;
            while (i < s.length() && "-0123456789.eE+".indexOf(s.charAt(i)) >= 0) {
                i++;
                n++;
            }
            if (n == 0) {
                err = true;
            }
        }
    }

    static Parsed parseBody(String body) {
        Parsed result = new Parsed();
        Parser p = new Parser(body);
        boolean seenName = false;
        boolean seenScore = false;
        boolean seenOk = false;

        p.skipSpaces();
        if (p.err || p.i >= body.length() || body.charAt(p.i) != '{') {
            return result;
        }
        p.i++;
        p.skipSpaces();
        if (!p.err && p.i < body.length() && body.charAt(p.i) == '}') {
            p.i++;
            p.skipSpaces();
            return result; // {} (or trailing junk) -- fields are missing, invalid
        }
        while (!p.err) {
            p.skipSpaces();
            String key = p.parseString();
            if (p.err) {
                break;
            }
            p.skipSpaces();
            if (p.i >= body.length() || body.charAt(p.i) != ':') {
                p.err = true;
                break;
            }
            p.i++;
            p.skipSpaces();
            switch (key) {
                case "name" -> {
                    if (p.i >= body.length() || body.charAt(p.i) != '"') {
                        p.err = true;
                        break;
                    }
                    result.name = p.parseString();
                    seenName = true;
                }
                case "score" -> {
                    result.score = p.parseInt();
                    seenScore = true;
                }
                case "ok" -> {
                    result.ok = p.parseBool();
                    seenOk = true;
                }
                default -> p.skipValue();
            }
            if (p.err) {
                break;
            }
            p.skipSpaces();
            if (p.i < body.length() && body.charAt(p.i) == ',') {
                p.i++;
                continue;
            }
            if (p.i < body.length() && body.charAt(p.i) == '}') {
                p.i++;
                break;
            }
            p.err = true;
        }
        if (p.err) {
            return result;
        }
        p.skipSpaces();
        if (p.i != body.length()) {
            return result;
        }
        result.valid = seenName && seenScore && seenOk;
        return result;
    }

    static void respond(HttpExchange exchange, int status, String contentType, String body)
            throws IOException {
        byte[] bytes = body.getBytes(StandardCharsets.UTF_8);
        exchange.getResponseHeaders().set("Content-Type", contentType);
        exchange.sendResponseHeaders(status, bytes.length);
        try (OutputStream out = exchange.getResponseBody()) {
            out.write(bytes);
        }
    }

    public static void main(String[] args) throws IOException {
        int port = 8080;
        if (args.length > 0) {
            try {
                port = Integer.parseInt(args[0]);
            } catch (NumberFormatException e) {
                System.err.println("invalid port: " + args[0]);
                System.exit(2);
            }
        }
        if (port < 1 || port > 65535) {
            System.err.println("port out of range: " + port);
            System.exit(2);
        }

        HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", port), 0);
        server.createContext("/", exchange -> {
            try {
                String body = new String(exchange.getRequestBody().readAllBytes(),
                        StandardCharsets.UTF_8);
                String method = exchange.getRequestMethod();
                String path = exchange.getRequestURI().getPath();
                if ("GET".equals(method) && "/healthz".equals(path)) {
                    respond(exchange, 200, "text/plain", "ok");
                } else if ("POST".equals(method) && "/echo".equals(path)) {
                    Parsed parsed = parseBody(body);
                    if (parsed.valid) {
                        String out = "{\"name\":\"" + parsed.name + "\",\"score\":"
                                + (parsed.score + 1) + ",\"ok\":"
                                + (parsed.ok ? "true" : "false") + "}";
                        respond(exchange, 200, "application/json", out);
                    } else {
                        respond(exchange, 400, "text/plain", "bad request");
                    }
                } else {
                    respond(exchange, 404, "text/plain", "not found");
                }
            } catch (IOException e) {
                // The peer went away mid-exchange; nothing useful can be sent.
            }
        });
        server.setExecutor(Executors.newCachedThreadPool());
        server.start();
        System.out.println("listening on http://127.0.0.1:" + port);
        System.out.flush();
    }
}
