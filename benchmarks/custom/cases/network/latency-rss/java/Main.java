// latency-rss (java entry) -- JDK builtin HTTP server only
// (com.sun.net.httpserver, shipped with the JDK; no external jars).
//
// Build (from the repository root):
//   javac -d benchmarks/.cache/build/latency-rss-java benchmarks/cases/network/latency-rss/java/Main.java
// Run:
//   java -cp benchmarks/.cache/build/latency-rss-java Main [port]
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /         -> 200 text/plain "health-server ok"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. HTTP/1.1 keep-alive is handled by the JDK server;
// a fixed pool of 16 threads serves the (bench: 8) persistent connections
// and is created once at startup.
//
// Allocation discipline (this benchmark measures steady-state RSS over a
// long soak): the three bodies are static final byte arrays reused for
// every request; handlers keep no per-request state beyond the exchange
// the JDK hands them, and a request body, if present, is read into a
// small scratch buffer and discarded without retaining. The pool size is
// fixed, so thread stacks cannot grow with request count.

import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpHandler;
import com.sun.net.httpserver.HttpServer;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.Executors;

public final class Main {
    private static final byte[] BODY_OK = "ok".getBytes(StandardCharsets.US_ASCII);
    private static final byte[] BODY_ROOT = "health-server ok".getBytes(StandardCharsets.US_ASCII);
    private static final byte[] BODY_NOT_FOUND = "not found".getBytes(StandardCharsets.US_ASCII);

    private static final HttpHandler ROUTES = exchange -> {
        try {
            discardBody(exchange);
            // Match the raw target: a query string makes it "anything else",
            // exactly like the entries that compare the raw request target.
            boolean noQuery = exchange.getRequestURI().getRawQuery() == null;
            String path = exchange.getRequestURI().getRawPath();
            if (noQuery && "GET".equals(exchange.getRequestMethod()) && "/healthz".equals(path)) {
                send(exchange, 200, BODY_OK);
            } else if (noQuery && "GET".equals(exchange.getRequestMethod()) && "/".equals(path)) {
                send(exchange, 200, BODY_ROOT);
            } else {
                send(exchange, 404, BODY_NOT_FOUND);
            }
        } catch (IOException e) {
            exchange.close();
        }
    };

    private static void send(HttpExchange exchange, int status, byte[] body) throws IOException {
        exchange.getResponseHeaders().set("Content-Type", "text/plain");
        // Explicit length: sendResponseHeaders with a known length sets
        // Content-Length (never chunked) on HTTP/1.1 keep-alive.
        exchange.sendResponseHeaders(status, body.length);
        try (OutputStream out = exchange.getResponseBody()) {
            out.write(body);
        }
    }

    private static void discardBody(HttpExchange exchange) throws IOException {
        // The bench sends GETs with no body; discarding keeps a stray body
        // from desynchronising the next request on this connection. The
        // chunk is scratch only and is never retained.
        byte[] scratch = new byte[1024];
        try (InputStream in = exchange.getRequestBody()) {
            while (in.read(scratch) >= 0) {
                // discard
            }
        }
    }

    public static void main(String[] args) {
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

        HttpServer server;
        try {
            server = HttpServer.create(new InetSocketAddress("127.0.0.1", port), 0);
        } catch (IOException e) {
            System.err.println("bind failed on port " + port + ": " + e.getMessage());
            System.exit(1);
            return;
        }
        server.createContext("/", ROUTES);
        server.setExecutor(Executors.newFixedThreadPool(16));
        server.start();
        System.out.println("listening on http://127.0.0.1:" + port);
        System.out.flush();
    }
}
