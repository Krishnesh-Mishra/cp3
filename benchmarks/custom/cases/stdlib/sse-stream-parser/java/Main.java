// sse-stream-parser (java entry) -- build 300,000 SSE events in memory, feed
// them to a streaming parser in LCG-sized chunks, hand-extract id+score from
// each `data:` payload, and fold id+score. Java's standard library has no
// JSON parser, so (like the json-parse-large Java entry) the payload fields
// are extracted with a small scan for the `"id":` / `"score":` integer
// fields; no third-party library is used and the result is identical.
//
// Event N (0-indexed): "id: N\n" + "data: {payload}\n" + "\n" where
// payload = {"id":N,"v":"t{N%1000}","score":(N*37)%100000} (compact, no spaces).
// Chunk sizes: LCG32 seed 12345, a=1664525, c=1013904223, size=1+(next()%113).
// Parser: buffer + start offset; append chunk; repeatedly find "\n\n" from
// start; extract the data: payload; h=(h*31+id+score)%1000003, count++.
// Compaction: after a chunk, if start>65536: buffer.delete(0,start), start=0
// (the StringBuilder equivalent of buffer=buffer[start:]).
// At the end, flush any remaining non-empty event.
//
// Expected output (two lines):
// 300000
// 150657

public class Main {
    private static final int EVENTS = 300_000;
    private static final long MOD = 1_000_003L;
    private static final int COMPACT_AT = 65_536;

    private static String buildText() {
        StringBuilder out = new StringBuilder(16_811_450);
        for (int n = 0; n < EVENTS; n++) {
            int score = (n * 37) % 100000;
            out.append("id: ").append(n);
            out.append("\ndata: {\"id\":").append(n);
            out.append(",\"v\":\"t").append(n % 1000);
            out.append("\",\"score\":").append(score);
            out.append("}\n\n");
        }
        return out.toString();
    }

    // Value of the integer field whose marker (e.g. "\"id\":") starts the
    // scan; digits only, matching the integer-only payload format.
    private static long extractInt(String payload, String marker) {
        int i = payload.indexOf(marker) + marker.length();
        long value = 0;
        while (i < payload.length()) {
            char c = payload.charAt(i);
            if (c < '0' || c > '9') {
                break;
            }
            value = value * 10 + (c - '0');
            i++;
        }
        return value;
    }

    public static void main(String[] args) {
        String text = buildText();
        int textLen = text.length();

        long h = 0;
        long count = 0;
        StringBuilder buf = new StringBuilder();
        int start = 0;
        int pos = 0;
        int state = 12345;

        while (pos < textLen) {
            state = state * 1664525 + 1013904223;
            int size = 1 + (int) ((state & 0xFFFF_FFFFL) % 113);
            if (pos + size > textLen) {
                size = textLen - pos;
            }
            buf.append(text, pos, pos + size);
            pos += size;

            while (true) {
                int idx = buf.indexOf("\n\n", start);
                if (idx < 0) {
                    break;
                }
                String event = buf.substring(start, idx);
                int d = event.indexOf("data: ");
                String payload = event.substring(d + 6);
                long id = extractInt(payload, "\"id\":");
                long score = extractInt(payload, "\"score\":");
                h = (h * 31 + id + score) % MOD;
                count++;
                start = idx + 2;
            }

            if (start > COMPACT_AT) {
                buf.delete(0, start);
                start = 0;
            }
        }

        if (start < buf.length()) {
            String event = buf.substring(start);
            int d = event.indexOf("data: ");
            String payload = event.substring(d + 6);
            long id = extractInt(payload, "\"id\":");
            long score = extractInt(payload, "\"score\":");
            h = (h * 31 + id + score) % MOD;
            count++;
        }

        System.out.println(count);
        System.out.println(h);
    }
}
