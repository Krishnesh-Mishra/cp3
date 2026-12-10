// runtime-soak (java entry) -- 2,000 sessions x 160 rounds of
// sequential mailbox receive + sleep(0) mock response + LCG update,
// with four persist/drop/reload cycles and a boolean RSS-growth check.
//
// Same workload, same constants and same output in every language
// entry. State init: state[a] = (97*a + 13) % MOD, so session 0's
// initial constant is 13. Each round r, sessions run in order
// a = 0..1999: msg reads the predecessor's current state (session 0
// reads its initial constant 13), msg = (pred + r) % MOD; after
// Thread.sleep(0), h = (msg*31 + a + r) % MOD; state[a] =
// (state[a]*1103515245 + 12345 + h) % MOD; acc = (acc + h) % MOD.
// After rounds 39/79/119/159 all states are written to a temp file
// (one integer per line), dropped, reloaded and deleted. Output:
// acc, then 1 iff memory growth < 512 MiB.
//
// RSS: Runtime totalMemory() - freeMemory(), a heap-used
// APPROXIMATION, not resident set size (Java stdlib exposes no RSS
// figure). It is documented here as an approximation; raw figures
// are never folded, only the boolean. The suite's benchlib
// peak-RSS sampler is the primary RSS observation.

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.List;

public class Main {
    private static final int SESSIONS = 2000;
    private static final int ROUNDS = 160;
    private static final long MOD = 1000003L;
    private static final long INIT0 = 13L;
    private static final long RSS_LIMIT = 512L * 1024L * 1024L;
    private static final String TMP_NAME = "cp3-bench-runtime-soak.txt";

    private static long rssBytes() {
        Runtime runtime = Runtime.getRuntime();
        return runtime.totalMemory() - runtime.freeMemory();
    }

    private static long[] persistAndReload(long[] state, Path file) throws IOException {
        StringBuilder text = new StringBuilder();
        for (long value : state) {
            text.append(value).append('\n');
        }
        Files.write(file, text.toString().getBytes(StandardCharsets.US_ASCII));
        List<String> lines = Files.readAllLines(file);
        long[] loaded = new long[SESSIONS];
        int count = 0;
        for (String line : lines) {
            if (!line.isEmpty()) {
                loaded[count] = Long.parseLong(line);
                count++;
            }
        }
        if (count != SESSIONS) {
            throw new IOException("wrong session count after reload: " + count);
        }
        Files.delete(file);
        return loaded;
    }

    public static void main(String[] args) throws Exception {
        Path file = Paths.get(System.getProperty("java.io.tmpdir"), TMP_NAME);
        long rssStart = rssBytes();

        long[] state = new long[SESSIONS];
        for (int a = 0; a < SESSIONS; a++) {
            state[a] = (97L * a + 13L) % MOD;
        }
        long acc = 0;

        for (int r = 0; r < ROUNDS; r++) {
            for (int a = 0; a < SESSIONS; a++) {
                long pred = a == 0 ? INIT0 : state[a - 1];
                long msg = (pred + r) % MOD;
                Thread.sleep(0); // mock response: zero-duration sleep
                long h = (msg * 31L + a + r) % MOD;
                state[a] = (state[a] * 1103515245L + 12345L + h) % MOD;
                acc = (acc + h) % MOD;
            }
            if ((r + 1) % 40 == 0) {
                long[] loaded = persistAndReload(state, file);
                state = null; // drop the old array
                state = loaded;
            }
        }

        long rssOk = rssBytes() - rssStart < RSS_LIMIT ? 1L : 0L;
        System.out.println(acc);
        System.out.println(rssOk);
    }
}
