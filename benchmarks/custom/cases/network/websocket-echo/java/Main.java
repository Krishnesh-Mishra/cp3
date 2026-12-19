// websocket-echo (java entry) -- Java standard library only (java.net,
// java.security.MessageDigest, java.util.Base64), hand-rolled RFC 6455.
//
// Build: javac -d <out> Main.java
// Run:   java -cp <out> Main [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz (plain HTTP, no upgrade) -> 200 text/plain "ok"
//   GET /ws with Upgrade: websocket + Sec-WebSocket-Key
//       -> 101 Switching Protocols (Upgrade: websocket, Connection: Upgrade,
//          Sec-WebSocket-Accept: base64(sha1(key + GUID))), then echo frames
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. One thread per connection. Frame handling: parse
// FIN/opcode/payload-len (7-bit, 16-bit, 64-bit forms), read the masking key
// when masked and unmask, accumulate fragmented messages until FIN, echo one
// unmasked frame with the same opcode/payload (minimal length encoding),
// ping -> pong with same payload, close -> close with same payload then close.

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Base64;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

public class Main {
    private static final String GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    private static final int OP_CONT = 0x0;
    private static final int OP_TEXT = 0x1;
    private static final int OP_BINARY = 0x2;
    private static final int OP_CLOSE = 0x8;
    private static final int OP_PING = 0x9;
    private static final int OP_PONG = 0xA;

    private static String computeAccept(String key) {
        try {
            MessageDigest digest = MessageDigest.getInstance("SHA-1");
            byte[] hash = digest.digest((key + GUID).getBytes(StandardCharsets.US_ASCII));
            return Base64.getEncoder().encodeToString(hash);
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException("SHA-1 unavailable", e);
        }
    }

    private static void sendFrame(OutputStream out, int opcode, byte[] payload) throws IOException {
        ByteArrayOutputStream head = new ByteArrayOutputStream();
        head.write(0x80 | opcode);
        int length = payload.length;
        if (length < 126) {
            head.write(length);
        } else if (length < 65536) {
            head.write(126);
            head.write((length >> 8) & 0xFF);
            head.write(length & 0xFF);
        } else {
            head.write(127);
            long wide = length;
            for (int shift = 56; shift >= 0; shift -= 8) {
                head.write((int) ((wide >> shift) & 0xFF));
            }
        }
        out.write(head.toByteArray());
        out.write(payload);
        out.flush();
    }

    private static byte[] readExact(InputStream in, int count) throws IOException {
        byte[] data = in.readNBytes(count);
        if (data.length < count) {
            throw new IOException("connection closed mid-frame");
        }
        return data;
    }

    private static void echoLoop(InputStream in, OutputStream out) throws IOException {
        int fragOpcode = -1;
        ByteArrayOutputStream fragPayload = new ByteArrayOutputStream();
        while (true) {
            int b0 = in.read();
            int b1 = in.read();
            if (b0 < 0 || b1 < 0) {
                return;
            }
            boolean fin = (b0 & 0x80) != 0;
            int opcode = b0 & 0x0F;
            boolean masked = (b1 & 0x80) != 0;
            long length = b1 & 0x7F;
            if (length == 126) {
                byte[] ext = readExact(in, 2);
                length = ((ext[0] & 0xFF) << 8) | (ext[1] & 0xFF);
            } else if (length == 127) {
                byte[] ext = readExact(in, 8);
                length = 0;
                for (byte b : ext) {
                    length = (length << 8) | (b & 0xFF);
                }
            }
            byte[] key = masked ? readExact(in, 4) : null;
            byte[] payload = readExact(in, (int) length);
            if (masked) {
                for (int i = 0; i < payload.length; i++) {
                    payload[i] ^= key[i % 4];
                }
            }

            if (opcode == OP_CLOSE) {
                sendFrame(out, OP_CLOSE, payload);
                return;
            } else if (opcode == OP_PING) {
                sendFrame(out, OP_PONG, payload);
                continue;
            } else if (opcode == OP_PONG) {
                continue;
            } else if (opcode == OP_CONT) {
                fragPayload.write(payload, 0, payload.length);
                if (!fin) {
                    continue;
                }
                opcode = fragOpcode;
                payload = fragPayload.toByteArray();
                fragOpcode = -1;
                fragPayload.reset();
            } else if (opcode == OP_TEXT || opcode == OP_BINARY) {
                if (!fin) {
                    fragOpcode = opcode;
                    fragPayload.reset();
                    fragPayload.write(payload, 0, payload.length);
                    continue;
                }
            } else {
                return;
            }
            sendFrame(out, opcode, payload);
        }
    }

    // Reads one request head up to and including the blank line. Bytes past
    // the head stay in the buffered stream for the frame loop.
    private static String readHead(InputStream in) throws IOException {
        ByteArrayOutputStream head = new ByteArrayOutputStream();
        int matched = 0;
        int b;
        while ((b = in.read()) >= 0) {
            head.write(b);
            if (head.size() > 65536) {
                throw new IOException("header block over limit");
            }
            if (b == "\r\n\r\n".charAt(matched)) {
                matched++;
                if (matched == 4) {
                    break;
                }
            } else {
                matched = (b == '\r') ? 1 : 0;
            }
        }
        if (matched != 4) {
            throw new IOException("connection closed during handshake");
        }
        return head.toString(StandardCharsets.ISO_8859_1);
    }

    private static void respond(OutputStream out, int status, String reason, String body) throws IOException {
        byte[] bodyBytes = body.getBytes(StandardCharsets.US_ASCII);
        String head = "HTTP/1.1 " + status + " " + reason + "\r\n"
                + "Content-Type: text/plain\r\n"
                + "Content-Length: " + bodyBytes.length + "\r\n"
                + "Connection: close\r\n\r\n";
        out.write(head.getBytes(StandardCharsets.US_ASCII));
        out.write(bodyBytes);
        out.flush();
    }

    private static void handle(Socket socket) {
        try (socket) {
            InputStream in = new BufferedInputStream(socket.getInputStream());
            OutputStream out = socket.getOutputStream();

            String text;
            try {
                text = readHead(in);
            } catch (IOException e) {
                return;
            }
            String[] lines = text.split("\r\n");
            String[] parts = lines.length > 0 ? lines[0].split(" ") : new String[0];
            String method = parts.length > 0 ? parts[0] : "";
            String path = parts.length > 1 ? parts[1] : "";
            Map<String, String> headers = new HashMap<>();
            for (int i = 1; i < lines.length; i++) {
                int colon = lines[i].indexOf(':');
                if (colon >= 0) {
                    headers.put(lines[i].substring(0, colon).trim().toLowerCase(Locale.ROOT),
                            lines[i].substring(colon + 1).trim());
                }
            }

            String key = headers.get("sec-websocket-key");
            boolean isWs = method.equals("GET") && path.equals("/ws")
                    && "websocket".equalsIgnoreCase(headers.getOrDefault("upgrade", ""))
                    && key != null;

            if (method.equals("GET") && path.equals("/healthz") && !isWs) {
                respond(out, 200, "OK", "ok");
            } else if (isWs) {
                String response = "HTTP/1.1 101 Switching Protocols\r\n"
                        + "Upgrade: websocket\r\n"
                        + "Connection: Upgrade\r\n"
                        + "Sec-WebSocket-Accept: " + computeAccept(key) + "\r\n"
                        + "\r\n";
                out.write(response.getBytes(StandardCharsets.US_ASCII));
                out.flush();
                echoLoop(in, out);
            } else {
                respond(out, 404, "Not Found", "not found");
            }
        } catch (IOException e) {
            // Peer went away mid-exchange; nothing useful left to do.
        }
    }

    public static void main(String[] args) throws IOException {
        int port = args.length > 0 ? Integer.parseInt(args[0]) : 8080;
        try (ServerSocket server = new ServerSocket(port, 128, InetAddress.getByName("127.0.0.1"))) {
            System.out.println("listening on http://127.0.0.1:" + port);
            System.out.flush();
            while (true) {
                Socket socket = server.accept();
                Thread.startVirtualThread(() -> handle(socket));
            }
        }
    }
}
