// json-stream-incremental (java entry) -- feed a 7,804,373-byte JSON array
// text to a hand-written incremental scanner in 64-byte fragments, extract
// each record object when its closing brace completes, hand-extract its
// fields from the record substring, and fold them.
//
// Java has no standard-library JSON parser, so, like the existing JSON rows,
// no JSON library is used at all: the hand extraction below finds "id":,
// "score":, "name":" and "tags":[ in the single completed record and reads
// the unsigned integers and quoted-string lengths there (see README).
//
// Expected output: 647211,120000.

public class Main {
    private static final int RECORDS = 120_000;
    private static final int FRAG = 64;
    private static final long MOD = 1_000_003L;

    private static String buildText() {
        StringBuilder out = new StringBuilder(7_900_000);
        out.append('[');
        for (int n = 0; n < RECORDS; n++) {
            if (n > 0) {
                out.append(',');
            }
            out.append("{\"id\":").append(n);
            out.append(",\"score\":").append((n * 29) % 100000);
            out.append(",\"name\":\"item-").append(n);
            out.append("\",\"tags\":[\"a\",\"bb\"]}");
        }
        out.append(']');
        return out.toString();
    }

    // Unsigned integer immediately after pat in s.
    private static long parseUintAfter(String s, String pat) {
        int p = s.indexOf(pat) + pat.length();
        long v = 0;
        while (p < s.length()) {
            char c = s.charAt(p);
            if (c < '0' || c > '9') {
                break;
            }
            v = v * 10 + (c - '0');
            p++;
        }
        return v;
    }

    // Length of the quoted string immediately after pat in s.
    private static long quotedLenAfter(String s, String pat) {
        int p = s.indexOf(pat) + pat.length();
        int q = s.indexOf('"', p);
        return q - p;
    }

    // Sum of the lengths of the quoted strings in the tags array of s.
    private static long tagLenSum(String s) {
        int p = s.indexOf("\"tags\":[") + "\"tags\":[".length();
        long sum = 0;
        while (p < s.length() && s.charAt(p) != ']') {
            if (s.charAt(p) == '"') {
                int q = s.indexOf('"', p + 1);
                sum += q - (p + 1);
                p = q + 1;
            } else {
                p++;
            }
        }
        return sum;
    }

    public static void main(String[] args) {
        String text = buildText();

        int depth = 0;
        boolean inStr = false;
        boolean esc = false;
        boolean inRec = false;
        StringBuilder rec = new StringBuilder(128);
        long h = 0;
        long count = 0;

        for (int off = 0; off < text.length(); off += FRAG) {
            int end = Math.min(off + FRAG, text.length());
            for (int k = off; k < end; k++) {
                char c = text.charAt(k);
                if (inRec) {
                    rec.append(c);
                }
                if (inStr) {
                    if (esc) {
                        esc = false;
                    } else if (c == '\\') {
                        esc = true;
                    } else if (c == '"') {
                        inStr = false;
                    }
                } else {
                    if (c == '"') {
                        inStr = true;
                        esc = false;
                    } else if (c == '{') {
                        if (depth == 1 && !inRec) {
                            inRec = true;
                            rec.setLength(0);
                            rec.append(c);
                        }
                        depth++;
                    } else if (c == '[') {
                        depth++;
                    } else if (c == '}') {
                        depth--;
                        if (inRec && depth == 1) {
                            String recText = rec.toString();
                            long id = parseUintAfter(recText, "\"id\":");
                            long score = parseUintAfter(recText, "\"score\":");
                            long nameLen = quotedLenAfter(recText, "\"name\":\"");
                            long tagSum = tagLenSum(recText);
                            h = (h * 31 + id + score + nameLen + tagSum) % MOD;
                            count++;
                            inRec = false;
                            rec.setLength(0);
                        }
                    } else if (c == ']') {
                        depth--;
                    }
                }
            }
        }

        System.out.println(h + "," + count);
    }
}
