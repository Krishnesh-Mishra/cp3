// static-files (java entry) -- JDK standard library only
// (com.sun.net.httpserver). The file table is generated in memory at startup
// (the documented adaptation: generated content instead of disk files, so
// every language serves byte-identical bodies).
//
// Build (from the repository root):
//   javac -d <classes-dir> benchmarks/cases/network/static-files/java/Main.java
// Run:
//   java -cp "<classes-dir>" Main [port]
//
// Contract, identical in every language entry:
//   GET /healthz          -> 200 text/plain "ok"
//   GET /static/hello.txt -> 200 text/plain "hello from static\n" (18 bytes)
//   GET /static/data.bin  -> 200 application/octet-stream, 65536 bytes,
//                            b[i] = (i * 31 + 7) % 256 for i in 0..65535
//   anything else (unknown path, unknown /static/ name, any path containing
//   "..", non-GET methods) -> 404 text/plain "not found". No directory
//   listing.
//
// Binds 127.0.0.1 only. The raw request path is routed on, so a path
// containing ".." is a 404 here rather than being normalized onto a file.

import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpServer;

import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.Executors;

public final class Main {
    // In-memory file table, built identically in every entry.
    private static final byte[] HELLO = "hello from static\n".getBytes(StandardCharsets.UTF_8);
    private static final byte[] DATA_BIN = buildDataBin();
    private static final byte[] OK = "ok".getBytes(StandardCharsets.UTF_8);
    private static final byte[] NOT_FOUND = "not found".getBytes(StandardCharsets.UTF_8);

    private static byte[] buildDataBin() {
        byte[] data = new byte[65536];
        for (int i = 0; i < data.length; i++) {
            data[i] = (byte) ((i * 31 + 7) % 256);
        }
        return data;
    }

    private static void handle(HttpExchange exchange) throws IOException {
        // Consume any request body so a following request on this
        // keep-alive connection parses cleanly.
        exchange.getRequestBody().readAllBytes();

        String method = exchange.getRequestMethod();
        String rawPath = exchange.getRequestURI().getRawPath();
        String path = rawPath == null ? "" : rawPath;

        int status = 404;
        String contentType = "text/plain";
        byte[] body = NOT_FOUND;
        if (!path.contains("..")) {
            if ("GET".equals(method) && "/healthz".equals(path)) {
                status = 200;
                body = OK;
            } else if ("GET".equals(method) && "/static/hello.txt".equals(path)) {
                status = 200;
                body = HELLO;
            } else if ("GET".equals(method) && "/static/data.bin".equals(path)) {
                status = 200;
                contentType = "application/octet-stream";
                body = DATA_BIN;
            }
        }

        exchange.getResponseHeaders().set("Content-Type", contentType);
        exchange.sendResponseHeaders(status, body.length);
        try (OutputStream out = exchange.getResponseBody()) {
            out.write(body);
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
        server.createContext("/", Main::handle);
        server.setExecutor(Executors.newCachedThreadPool());
        server.start();

        System.out.println("listening on http://127.0.0.1:" + port);
        System.out.flush();
    }
}
