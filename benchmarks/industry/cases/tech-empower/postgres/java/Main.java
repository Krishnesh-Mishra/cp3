// TechEmpower FrameworkBenchmarks - Postgres (Java, JDK stdlib only, single file, default package)
//
// Routes (all GET, bind 127.0.0.1, args[0] port else PORT env default 8080):
//   /db                   -> 200 application/json {"id":<id>,"randomNumber":<n>} (random id 1..10000)
//   /queries?queries=N    -> 200 application/json [ ... ] (N clamped to 1..500, default 1)
//   /fortunes             -> 200 text/html; charset=utf-8 (sorted, HTML-escaped fortunes table)
//   /updates?queries=N    -> 200 application/json [ ... ] (N clamped to 1..500, default 1)
//
// Pooling: PostgreSQL connections are pooled (BlockingQueue, max worker count, created
// lazily; one checkout per DB-backed HTTP request, returned in finally after
// use, discarded on exception, blocking when exhausted).
//
// Env:
//   PORT              default 8080
//   CP3_PG_HOST       default 127.0.0.1
//   CP3_PG_PORT       default 5432
//   CP3_PG_DB         default helloworld
//   CP3_PG_USER       default postgres
//   CP3_PG_PASSWORD   default postgres
//
// Build: javac Main.java
// Run:   java Main
//
// Deviation: No JDBC driver / build tool. Uses a static minimal PostgreSQL
// wire-protocol client over java.net.Socket (trust / cleartext auth only,
// simple query protocol only; no SASL/MD5, no prepared statements).
// PG connections are pooled (max worker count, see PG_IDLE/PG_SLOTS below).
// SQL is static except for internally generated random integers.

import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpServer;

import java.io.BufferedInputStream;
import java.io.BufferedOutputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;
import java.util.concurrent.BlockingQueue;
import java.util.concurrent.Executors;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.Semaphore;
import java.util.concurrent.ThreadLocalRandom;

public final class Main {

    private static final String PG_HOST = envOrDefault("CP3_PG_HOST", "127.0.0.1");
    private static final int PG_PORT = envIntOrDefault("CP3_PG_PORT", 5432);
    private static final String PG_DB = envOrDefault("CP3_PG_DB", "helloworld");
    private static final String PG_USER = envOrDefault("CP3_PG_USER", "postgres");
    private static final String PG_PASSWORD = envOrDefault("CP3_PG_PASSWORD", "postgres");


    // PostgreSQL connection pool: PG_SLOTS bounds how many connections exist
    // (checkout blocks when all slots are in use); PG_IDLE holds returned ones.
    private static final int PG_POOL_MAX = Math.max(1, envIntOrDefault("CP3_WORKERS", Runtime.getRuntime().availableProcessors()));
    private static final Semaphore PG_SLOTS = new Semaphore(PG_POOL_MAX, true);
    private static final BlockingQueue<PgClient> PG_IDLE = new LinkedBlockingQueue<>(PG_POOL_MAX);

    private static PgClient checkout() throws IOException {
        try {
            PG_SLOTS.acquire();
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            throw new IOException("interrupted while waiting for a PG connection", e);
        }
        PgClient pooled = PG_IDLE.poll();
        if (pooled != null) {
            return pooled;
        }
        try {
            return connect();
        } catch (IOException | RuntimeException e) {
            PG_SLOTS.release();
            throw e;
        }
    }

    private static void checkin(PgClient pg) {
        PG_IDLE.offer(pg);
        PG_SLOTS.release();
    }

    private static void discard(PgClient pg) {
        try {
            pg.close();
        } catch (RuntimeException ignored) {
            // Best effort: the slot is freed either way.
        }
        PG_SLOTS.release();
    }

    private record Response(int status, String contentType, byte[] body) {
    }

    private record Fortune(int id, String message) {
    }

    private record PgMessage(int type, byte[] payload) {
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

    private static Response route(HttpExchange exchange) throws IOException {
        String path = exchange.getRequestURI().getPath();
        if (path == null) {
            path = "";
        }
        return switch (path) {
            case "/db" -> db();
            case "/queries" -> queries(clampQueries(exchange));
            case "/fortunes" -> fortunes();
            case "/updates" -> updates(clampQueries(exchange));
            default -> new Response(404, null, new byte[0]);
        };
    }

    private static Response db() throws IOException {
        int id = ThreadLocalRandom.current().nextInt(1, 10001);
        PgClient pg = checkout();
        boolean ok = false;
        try {
            List<List<String>> rows = pg.query(
                    "SELECT id, randomnumber FROM world WHERE id=" + id);
            if (rows.isEmpty()) {
                throw new IOException("World not found: " + id);
            }
            List<String> row = rows.get(0);
            int rowId = Integer.parseInt(row.get(0));
            int randomNumber = Integer.parseInt(row.get(1));
            String body = "{\"id\":" + rowId + ",\"randomNumber\":" + randomNumber + "}";
            ok = true;
            return new Response(200, "application/json", body.getBytes(StandardCharsets.UTF_8));
        } finally {
            if (ok) {
                checkin(pg);
            } else {
                discard(pg);
            }
        }
    }

    private static Response queries(int n) throws IOException {
        StringBuilder sb = new StringBuilder();
        sb.append('[');
        PgClient pg = checkout();
        boolean ok = false;
        try {
            pg.sendWorlds(n);
            for (int i = 0; i < n; i++) {
                List<List<String>> rows = pg.readResult();
                if (rows.isEmpty()) throw new IOException("World not found");
                List<String> row = rows.get(0);
                int rowId = Integer.parseInt(row.get(0));
                int randomNumber = Integer.parseInt(row.get(1));
                if (i > 0) {
                    sb.append(',');
                }
                sb.append("{\"id\":").append(rowId)
                        .append(",\"randomNumber\":").append(randomNumber).append('}');
            }
            ok = true;
        } finally {
            if (ok) {
                checkin(pg);
            } else {
                discard(pg);
            }
        }
        sb.append(']');
        return new Response(200, "application/json", sb.toString().getBytes(StandardCharsets.UTF_8));
    }

    private static Response fortunes() throws IOException {
        List<Fortune> fortunes = new ArrayList<>();
        PgClient pg = checkout();
        boolean ok = false;
        try {
            List<List<String>> rows = pg.query("SELECT id, message FROM fortune");
            for (List<String> row : rows) {
                int id = Integer.parseInt(row.get(0));
                String message = row.get(1) == null ? "" : row.get(1);
                fortunes.add(new Fortune(id, message));
            }
            ok = true;
        } finally {
            if (ok) {
                checkin(pg);
            } else {
                discard(pg);
            }
        }
        fortunes.add(new Fortune(0, "Additional fortune added at request time."));
        fortunes.sort(Comparator.comparing(Fortune::message));

        StringBuilder sb = new StringBuilder();
        sb.append("<!DOCTYPE html><html><head><title>Fortunes</title></head><body><table>"
                + "<tr><th>id</th><th>message</th></tr>");
        for (Fortune fortune : fortunes) {
            sb.append("<tr><td>").append(fortune.id()).append("</td><td>")
                    .append(htmlEscape(fortune.message())).append("</td></tr>");
        }
        sb.append("</table></body></html>");
        return new Response(200, "text/html; charset=utf-8",
                sb.toString().getBytes(StandardCharsets.UTF_8));
    }

    private static Response updates(int n) throws IOException {
        StringBuilder sb = new StringBuilder();
        sb.append('[');
        PgClient pg = checkout();
        boolean ok = false;
        try {
            pg.sendWorlds(n);
            List<String> writes = new ArrayList<>(n);
            for (int i = 0; i < n; i++) {
                List<List<String>> rows = pg.readResult();
                if (rows.isEmpty()) throw new IOException("World not found");
                int id = Integer.parseInt(rows.get(0).get(0));
                int newRandomNumber = ThreadLocalRandom.current().nextInt(1, 10001);
                writes.add("UPDATE world SET randomnumber=" + newRandomNumber + " WHERE id=" + id);
                if (i > 0) sb.append(',');
                sb.append("{\"id\":").append(id)
                        .append(",\"randomNumber\":").append(newRandomNumber).append('}');
            }
            pg.sendQueries(writes);
            for (int i = 0; i < n; i++) pg.readResult();
            ok = true;
        } finally {
            if (ok) {
                checkin(pg);
            } else {
                discard(pg);
            }
        }
        sb.append(']');
        return new Response(200, "application/json", sb.toString().getBytes(StandardCharsets.UTF_8));
    }

    private static String htmlEscape(String s) {
        StringBuilder sb = new StringBuilder(s.length());
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            switch (c) {
                case '&' -> sb.append("&amp;");
                case '<' -> sb.append("&lt;");
                case '>' -> sb.append("&gt;");
                case '"' -> sb.append("&quot;");
                case '\'' -> sb.append("&#x27;");
                default -> sb.append(c);
            }
        }
        return sb.toString();
    }

    private static int clampQueries(HttpExchange exchange) {
        String raw = exchange.getRequestURI().getRawQuery();
        if (raw == null || raw.isEmpty()) {
            return 1;
        }
        for (String pair : raw.split("&")) {
            int eq = pair.indexOf('=');
            String key = eq >= 0 ? pair.substring(0, eq) : pair;
            if ("queries".equals(key)) {
                String value = eq >= 0 && eq + 1 < pair.length() ? pair.substring(eq + 1) : "";
                try {
                    int n = Integer.parseInt(value.trim());
                    if (n < 1) {
                        return 1;
                    }
                    if (n > 500) {
                        return 500;
                    }
                    return n;
                } catch (NumberFormatException e) {
                    return 1;
                }
            }
        }
        return 1;
    }

    private static PgClient connect() throws IOException {
        return new PgClient(PG_HOST, PG_PORT, PG_USER, PG_PASSWORD, PG_DB);
    }

    private static String envOrDefault(String name, String defaultValue) {
        String value = System.getenv(name);
        return value == null || value.isEmpty() ? defaultValue : value;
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

    /**
     * Minimal PostgreSQL wire-protocol client (simple query protocol only).
     * Supports trust (auth 0) and cleartext password (auth 3) authentication.
     */
    static final class PgClient implements AutoCloseable {
        private final Socket socket;
        private final DataInputStream in;
        private final DataOutputStream out;

        PgClient(String host, int port, String user, String password, String database) throws IOException {
            socket = new Socket();
            socket.connect(new InetSocketAddress(host, port), 10000);
            socket.setSoTimeout(30000);
            socket.setTcpNoDelay(true);
            in = new DataInputStream(new BufferedInputStream(socket.getInputStream(), 8192));
            out = new DataOutputStream(new BufferedOutputStream(socket.getOutputStream(), 8192));
            try {
                sendStartupMessage(user, database);
                authenticate(password);
            } catch (IOException | RuntimeException e) {
                try {
                    socket.close();
                } catch (IOException ignored) {
                    // Best effort cleanup.
                }
                throw e;
            }
        }

        private void sendStartupMessage(String user, String database) throws IOException {
            ByteArrayOutputStream buffer = new ByteArrayOutputStream();
            DataOutputStream data = new DataOutputStream(buffer);
            data.writeInt(0); // length placeholder, backpatched below
            data.writeInt(196608); // protocol version 3.0
            data.write("user\0".getBytes(StandardCharsets.UTF_8));
            data.write(user.getBytes(StandardCharsets.UTF_8));
            data.writeByte(0);
            data.write("database\0".getBytes(StandardCharsets.UTF_8));
            data.write(database.getBytes(StandardCharsets.UTF_8));
            data.writeByte(0);
            data.writeByte(0);
            data.flush();

            byte[] packet = buffer.toByteArray();
            int length = packet.length;
            packet[0] = (byte) (length >>> 24);
            packet[1] = (byte) (length >>> 16);
            packet[2] = (byte) (length >>> 8);
            packet[3] = (byte) length;
            out.write(packet);
            out.flush();
        }

        private void authenticate(String password) throws IOException {
            while (true) {
                PgMessage message = readMessage();
                switch (message.type()) {
                    case 'R' -> {
                        if (message.payload().length < 4) {
                            throw new IOException("Invalid authentication message");
                        }
                        int authCode = ByteBuffer.wrap(message.payload()).getInt();
                        if (authCode == 0) {
                            // Authentication ok.
                        } else if (authCode == 3) {
                            sendPasswordMessage(password);
                        } else {
                            throw new IOException(
                                    "Unsupported authentication method: " + authCode
                                            + " (only trust/cleartext supported)");
                        }
                    }
                    case 'E' -> throw new IOException(
                            "PostgreSQL error: " + parseErrorMessage(message.payload()));
                    case 'Z' -> {
                        return;
                    }
                    default -> {
                        // 'S' ParameterStatus, 'K' BackendKeyData, 'N' NoticeResponse: skip.
                    }
                }
            }
        }

        private void sendPasswordMessage(String password) throws IOException {
            byte[] passwordBytes = password.getBytes(StandardCharsets.UTF_8);
            out.writeByte('p');
            out.writeInt(4 + passwordBytes.length + 1);
            out.write(passwordBytes);
            out.writeByte(0);
            out.flush();
        }

        void sendWorlds(int count) throws IOException {
            List<String> statements = new ArrayList<>(count);
            for (int i = 0; i < count; i++) {
                int id = ThreadLocalRandom.current().nextInt(1, 10001);
                statements.add("SELECT id, randomnumber FROM world WHERE id=" + id);
            }
            sendQueries(statements);
        }

        List<List<String>> query(String sql) throws IOException {
            sendQueries(List.of(sql));
            return readResult();
        }

        void sendQueries(List<String> statements) throws IOException {
            // Each Q produces its own ReadyForQuery. Flush once per group.
            for (String sql : statements) {
                byte[] sqlBytes = sql.getBytes(StandardCharsets.UTF_8);
                out.writeByte('Q');
                out.writeInt(4 + sqlBytes.length + 1);
                out.write(sqlBytes);
                out.writeByte(0);
            }
            out.flush();
        }

        List<List<String>> readResult() throws IOException {
            List<List<String>> rows = new ArrayList<>();
            String error = null;
            while (true) {
                PgMessage message = readMessage();
                switch (message.type()) {
                    case 'D' -> rows.add(parseDataRow(message.payload()));
                    case 'E' -> error = parseErrorMessage(message.payload());
                    case 'Z' -> {
                        if (error != null) {
                            throw new IOException("PostgreSQL error: " + error);
                        }
                        return rows;
                    }
                    default -> {
                        // 'T' RowDescription, 'C' CommandComplete, 'N' NoticeResponse,
                        // 'S' ParameterStatus, 'K' BackendKeyData, 'I' EmptyQueryResponse: skip.
                    }
                }
            }
        }

        private PgMessage readMessage() throws IOException {
            int type = in.read();
            if (type == -1) {
                throw new EOFException("PostgreSQL connection closed");
            }
            int length = in.readInt();
            if (length < 4) {
                throw new IOException("Invalid PostgreSQL message length: " + length);
            }
            byte[] payload = new byte[length - 4];
            in.readFully(payload);
            return new PgMessage(type, payload);
        }

        private static List<String> parseDataRow(byte[] payload) {
            ByteBuffer buffer = ByteBuffer.wrap(payload);
            int fieldCount = buffer.getShort();
            List<String> row = new ArrayList<>(fieldCount);
            for (int i = 0; i < fieldCount; i++) {
                int columnLength = buffer.getInt();
                if (columnLength == -1) {
                    row.add(null);
                } else {
                    byte[] bytes = new byte[columnLength];
                    buffer.get(bytes);
                    row.add(new String(bytes, StandardCharsets.UTF_8));
                }
            }
            return row;
        }

        private static String parseErrorMessage(byte[] payload) {
            String message = null;
            int i = 0;
            while (i < payload.length) {
                byte code = payload[i++];
                if (code == 0) {
                    break;
                }
                int start = i;
                while (i < payload.length && payload[i] != 0) {
                    i++;
                }
                String value = new String(payload, start, i - start, StandardCharsets.UTF_8);
                if (code == 'M') {
                    message = value;
                }
                i++; // skip the NUL terminator
            }
            return message != null ? message : "unknown error";
        }

        @Override
        public void close() {
            try {
                if (!socket.isClosed()) {
                    try {
                        out.writeByte('X');
                        out.writeInt(4);
                        out.flush();
                    } catch (IOException ignored) {
                        // Best effort termination.
                    }
                }
            } finally {
                try {
                    socket.close();
                } catch (IOException ignored) {
                    // Best effort cleanup.
                }
            }
        }
    }
}
