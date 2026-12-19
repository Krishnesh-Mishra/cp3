// state-hibernate-resume (java entry) -- 40,000 state records hibernate to
// an NDJSON tmpfile and resume, 3 cycles.
//
// Same workload, same constants and same output as every other entry. Records
// are Rec values {id, state, hist[24], pending[6]}. Each cycle writes every
// record as one compact JSON line to the fixed working-directory file
// state-hibernate.tmp, drops the in-memory list, reads the file back, parses
// each line, and advances state = (state * 31 + sum(hist) + pending length)
// % 1000000007. The file is deleted after each cycle. Prints one integer:
// the sum of all states modulo 1000000007 after 3 cycles.
//
// Java has no standard-library JSON surface, so this entry formats the fixed
// int-only NDJSON line directly and scans the integers back in field order
// (the json-roundtrip case's Java entry carries a hand-written parser for
// the same reason). The bytes written and the values parsed are identical
// to the JSON lines the other entries produce.

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;

public class Main {
    private static final int RECORDS = 40000;
    private static final int HIST_N = 24;
    private static final int PEND_N = 6;
    private static final int CYCLES = 3;
    private static final long MOD = 1000000007L;
    private static final Path FILE = Paths.get("state-hibernate.tmp");

    private static final class Rec {
        long id;
        long state;
        final long[] hist = new long[HIST_N];
        final long[] pending = new long[PEND_N];
    }

    private static void appendLine(StringBuilder out, Rec r) {
        out.append("{\"id\":").append(r.id);
        out.append(",\"state\":").append(r.state);
        out.append(",\"hist\":[");
        for (int j = 0; j < HIST_N; j++) {
            if (j > 0) {
                out.append(',');
            }
            out.append(r.hist[j]);
        }
        out.append("],\"pending\":[");
        for (int k = 0; k < PEND_N; k++) {
            if (k > 0) {
                out.append(',');
            }
            out.append(r.pending[k]);
        }
        out.append("]}\n");
    }

    // Scan the 32 integers of one fixed-format line in field order:
    // id, state, hist[0..24), pending[0..6). Every value this workload emits
    // is >= 0, and the keys contain no digits.
    private static Rec parseLine(String text) {
        Rec r = new Rec();
        long[] values = new long[32];
        int n = 0;
        int i = 0;
        while (i < text.length()) {
            char c = text.charAt(i);
            if (c >= '0' && c <= '9') {
                long v = 0;
                while (i < text.length()) {
                    char d = text.charAt(i);
                    if (d < '0' || d > '9') {
                        break;
                    }
                    v = v * 10 + (d - '0');
                    i++;
                }
                values[n++] = v;
            } else {
                i++;
            }
        }
        r.id = values[0];
        r.state = values[1];
        for (int j = 0; j < HIST_N; j++) {
            r.hist[j] = values[2 + j];
        }
        for (int k = 0; k < PEND_N; k++) {
            r.pending[k] = values[2 + HIST_N + k];
        }
        return r;
    }

    public static void main(String[] args) throws IOException {
        List<Rec> records = new ArrayList<>(RECORDS);
        for (long i = 0; i < RECORDS; i++) {
            Rec r = new Rec();
            r.id = i;
            r.state = (i * 31 + 7) % MOD;
            for (int j = 0; j < HIST_N; j++) {
                r.hist[j] = ((i + 1) * (j + 3) + 17L * j + 5) % 100;
            }
            for (int k = 0; k < PEND_N; k++) {
                r.pending[k] = ((i + 1) * (k + 7) + 29L * k + 3) % 50;
            }
            records.add(r);
        }

        for (int cycle = 0; cycle < CYCLES; cycle++) {
            StringBuilder text = new StringBuilder(records.size() * 200);
            for (Rec r : records) {
                appendLine(text, r);
            }
            Files.write(FILE, text.toString().getBytes(StandardCharsets.UTF_8));
            String read = new String(Files.readAllBytes(FILE), StandardCharsets.UTF_8);
            List<Rec> next = new ArrayList<>(records.size());
            for (String line : read.split("\n")) {
                if (line.isEmpty()) {
                    continue;
                }
                Rec r = parseLine(line);
                long sumHist = 0;
                for (long v : r.hist) {
                    sumHist += v;
                }
                r.state = (r.state * 31 + sumHist + PEND_N) % MOD;
                next.add(r);
            }
            Files.delete(FILE);
            records = next;
        }

        long total = 0;
        for (Rec r : records) {
            total = (total + r.state) % MOD;
        }
        System.out.println(total);
    }
}
