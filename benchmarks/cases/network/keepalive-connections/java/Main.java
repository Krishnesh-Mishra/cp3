// keepalive-connections (java entry) -- JDK only: raw ServerSocket, no
// external libraries (the JDK com.sun.net.httpserver.HttpServer exposes
// no connection lifecycle hook, so /count needs the socket layer).
//
// Build:  javac -d <classes-dir> Main.java
// Run:    java -cp <classes-dir> Main [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz  -> 200 text/plain "ok"
//   GET /count    -> 200 text/plain "<currently open client connections>"
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One thread per accepted connection; a shared
// AtomicLong is incremented on accept and decremented in a finally block
// when the connection thread finishes (client close or socket error).
// Each thread loops reading sequential requests on its connection
// (HTTP/1.1 keep-alive) until the client closes it, sends
// Connection: close, or the peer errors. Request bodies (per
// Content-Length) are consumed before the next request is parsed. Query
// strings are stripped from the request target before routing.

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.atomic.AtomicLong;

public final class Main {
    private static final AtomicLong OPEN = new AtomicLong();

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

        ServerSocket server;
        try {
            server = new ServerSocket();
            server.setReuseAddress(true);
            server.bind(new InetSocketAddress("127.0.0.1", port), 4096);
        } catch (IOException e) {
            System.err.println("bind failed on port " + port + ": " + e.getMessage());
            System.exit(1);
            return;
        }

        System.out.println("listening on http://127.0.0.1:" + port);
        System.out.flush();

        for (;;) {
            Socket client;
            try {
                client = server.accept();
            } catch (IOException e) {
                continue;
            }
            OPEN.incrementAndGet();
            Thread thread = new Thread(() -> serve(client));
            thread.start();
        }
    }

    private static void serve(Socket client) {
        try {
            client.setTcpNoDelay(true);
            InputStream in = client.getInputStream();
            OutputStream out = client.getOutputStream();
            ByteArrayOutputStream buffer = new ByteArrayOutputStream();
            byte[] chunk = new byte[4096];

            for (;;) {
                // Accumulate one full request (head + Content-Length body).
                int headEnd = findHeadEnd(buffer);
                while (headEnd < 0) {
                    if (buffer.size() > 65536) {
                        return;
                    }
                    int n = in.read(chunk);
                    if (n < 0) {
                        return;
                    }
                    buffer.write(chunk, 0, n);
                    headEnd = findHeadEnd(buffer);
                }

                String head = new String(buffer.toByteArray(), 0, headEnd, StandardCharsets.ISO_8859_1);
                String[] lines = head.split("\r\n", -1);
                String[] first = lines[0].split(" ", 3);
                String method = first.length > 0 ? first[0] : "";
                String target = first.length > 1 ? first[1] : "";
                String version = first.length > 2 ? first[2].trim() : "";

                long contentLength = 0;
                String connectionHeader = "";
                for (int i = 1; i < lines.length; i++) {
                    int colon = lines[i].indexOf(':');
                    if (colon < 0) {
                        continue;
                    }
                    String name = lines[i].substring(0, colon).trim().toLowerCase();
                    String value = lines[i].substring(colon + 1).trim();
                    if (name.equals("content-length")) {
                        try {
                            contentLength = Math.max(0, Long.parseLong(value));
                        } catch (NumberFormatException e) {
                            contentLength = 0;
                        }
                    } else if (name.equals("connection")) {
                        connectionHeader = value.toLowerCase();
                    }
                }

                long total = headEnd + 4L + contentLength;
                while (buffer.size() < total) {
                    if (buffer.size() > 65536 + contentLength) {
                        return;
                    }
                    int n = in.read(chunk);
                    if (n < 0) {
                        return;
                    }
                    buffer.write(chunk, 0, n);
                }
                byte[] rest = new byte[(int) (buffer.size() - total)];
                System.arraycopy(buffer.toByteArray(), (int) total, rest, 0, rest.length);
                buffer.reset();
                buffer.write(rest, 0, rest.length);

                String path = target;
                int q = path.indexOf('?');
                if (q >= 0) {
                    path = path.substring(0, q);
                }

                boolean keepAlive = version.equals("HTTP/1.0")
                        ? connectionHeader.contains("keep-alive")
                        : !connectionHeader.contains("close");

                int status;
                String reason;
                String body;
                if (method.equals("GET") && path.equals("/healthz")) {
                    status = 200;
                    reason = "OK";
                    body = "ok";
                } else if (method.equals("GET") && path.equals("/count")) {
                    status = 200;
                    reason = "OK";
                    body = Long.toString(OPEN.get());
                } else {
                    status = 404;
                    reason = "Not Found";
                    body = "not found";
                }

                String response = "HTTP/1.1 " + status + " " + reason + "\r\n"
                        + "Content-Type: text/plain\r\n"
                        + "Content-Length: " + body.length() + "\r\n"
                        + "Connection: " + (keepAlive ? "keep-alive" : "close") + "\r\n"
                        + "\r\n" + body;
                out.write(response.getBytes(StandardCharsets.ISO_8859_1));
                out.flush();

                if (!keepAlive) {
                    return;
                }
            }
        } catch (IOException e) {
            // Peer closed or reset the connection; the finally block counts it out.
        } finally {
            OPEN.decrementAndGet();
            try {
                client.close();
            } catch (IOException ignored) {
            }
        }
    }

    private static int findHeadEnd(ByteArrayOutputStream buffer) {
        byte[] bytes = buffer.toByteArray();
        for (int i = 0; i + 3 < bytes.length; i++) {
            if (bytes[i] == '\r' && bytes[i + 1] == '\n' && bytes[i + 2] == '\r' && bytes[i + 3] == '\n') {
                return i;
            }
        }
        return -1;
    }
}
