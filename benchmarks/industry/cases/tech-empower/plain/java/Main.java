// TechEmpower FrameworkBenchmarks - Plain (Java, JDK stdlib only, single file, default package)
//
// Routes (all GET, bind 127.0.0.1, args[0] port else PORT env default 8080):
//   /plaintext            -> 200 text/plain "Hello, World!"
//   /json                 -> 200 application/json {"message":"Hello, World!"}
//   anything else         -> 404
//
// This is the PLAIN case: no database (no PostgreSQL, no Redis) and no
// JDBC driver. The database-backed siblings live in ../postgres/ and
// ../cache/ flavours of this case.
//
// Env:
//   PORT              default 8080
//
// Build: javac Main.java
// Run:   java Main

import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpServer;

import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.Executors;

public final class Main {

    private record Response(int status, String contentType, byte[] body) {
    }

    private Main() {
    }

    public static void main(String[] args) throws IOException {
        int port = envIntOrDefault("PORT", 8080);
        if (args.length > 0 && args[0] != null && !args[0].isEmpty()) {
            try {
                port = Integer.parseInt(args[0].trim());
            } catch (NumberFormatException ignored) {
                // Keep PORT env / default when args[0] is not a valid port.
            }
        }
        HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", port), 0);
        server.createContext("/", Main::handle);
        server.setExecutor(Executors.newCachedThreadPool());
        server.start();
        System.out.println("Listening on 127.0.0.1:" + port);
        Object lock = new Object();
        synchronized (lock) {
            try {
                lock.wait();
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
    }

    private static void handle(HttpExchange exchange) {
        boolean sent = false;
        try {
            Response response = route(exchange);
            if (response.contentType() != null) {
                exchange.getResponseHeaders().set("Content-Type", response.contentType());
            }
            byte[] bytes = response.body();
            sent = true;
            exchange.sendResponseHeaders(response.status(), bytes.length);
            try (OutputStream os = exchange.getResponseBody()) {
                os.write(bytes);
            }
        } catch (Exception e) {
            if (!sent) {
                try {
                    exchange.sendResponseHeaders(500, 0);
                    exchange.getResponseBody().close();
                } catch (Exception ignored) {
                    // Best effort only; never kill the server.
                }
            }
        } finally {
            try {
                exchange.close();
            } catch (Exception ignored) {
                // Nothing useful to do here.
            }
        }
    }

    private static Response route(HttpExchange exchange) {
        String path = exchange.getRequestURI().getPath();
        if (path == null) {
            path = "";
        }
        return switch (path) {
            case "/plaintext" -> new Response(200, "text/plain",
                    "Hello, World!".getBytes(StandardCharsets.UTF_8));
            case "/json" -> new Response(200, "application/json",
                    "{\"message\":\"Hello, World!\"}".getBytes(StandardCharsets.UTF_8));
            default -> new Response(404, null, new byte[0]);
        };
    }

    private static int envIntOrDefault(String name, int defaultValue) {
        String value = System.getenv(name);
        if (value == null || value.isEmpty()) {
            return defaultValue;
        }
        try {
            return Integer.parseInt(value.trim());
        } catch (NumberFormatException e) {
            return defaultValue;
        }
    }
}
