// large-response (java entry) -- JDK built-in HTTP server (com.sun.net.httpserver).
//
// Build (from the repository root):
//   javac -d <classes-dir> benchmarks/cases/network/large-response/java/Main.java
// Run:
//   java -cp <classes-dir> Main [port]
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /big      -> 200 application/octet-stream, Content-Length 1048576,
//                    body bytes b[i] = (i * 31 + 7) % 256 for i in 0..1048575
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. The 1 MiB body is generated once at startup.

import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpServer;

import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.Executors;

public final class Main {
    private static final int BODY_SIZE = 1048576;
    private static final byte[] BODY = buildBody();
    private static final byte[] OK = "ok".getBytes(StandardCharsets.US_ASCII);
    private static final byte[] NOT_FOUND = "not found".getBytes(StandardCharsets.US_ASCII);

    private static byte[] buildBody() {
        byte[] body = new byte[BODY_SIZE];
        for (int i = 0; i < BODY_SIZE; i++) {
            body[i] = (byte) ((i * 31 + 7) % 256);
        }
        return body;
    }

    private static void handle(HttpExchange exchange) throws IOException {
        try {
            String method = exchange.getRequestMethod();
            String path = exchange.getRequestURI().getPath();
            if ("GET".equals(method) && "/healthz".equals(path)) {
                send(exchange, 200, "text/plain", OK);
            } else if ("GET".equals(method) && "/big".equals(path)) {
                send(exchange, 200, "application/octet-stream", BODY);
            } else {
                send(exchange, 404, "text/plain", NOT_FOUND);
            }
        } finally {
            exchange.close();
        }
    }

    private static void send(HttpExchange exchange, int status, String contentType, byte[] body)
            throws IOException {
        exchange.getResponseHeaders().set("Content-Type", contentType);
        // A positive length sets Content-Length and the body is written fully.
        exchange.sendResponseHeaders(status, body.length);
        try (OutputStream out = exchange.getResponseBody()) {
            out.write(body);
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

        HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", port), 128);
        server.createContext("/", Main::handle);
        server.setExecutor(Executors.newCachedThreadPool());
        server.start();
        System.out.println("listening on http://127.0.0.1:" + port);
        System.out.flush();
    }
}
