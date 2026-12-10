// async-task-churn (java entry) -- 600,000 sequential iterations, each
// submitting one fresh virtual-thread task that is get()-awaited at once.
//
// Task i builds the 64-char payload string with char
// j = (char)(97 + ((i + 7*j) % 26)) for j=0..63 and sumCodes (the sum
// of its char codes) in the main loop, then one fresh virtual-thread
// task captures (i, payload, sumCodes), hits Thread.yield() three
// times (plus one extra yield when i % 4096 == 0), and returns
// i + sumCodes + payload.length(). The main loop calls future.get()
// at once (no retention list), folds
// total = (total + contribution) % 1000000007, and drops the task.
// Thread.yield() is Java's zero-delay yield checkpoint and the
// async-equivalent mechanism in this shape: there is no
// resolved-promise await in Java, so the virtual-thread + yield +
// Future.get() spelling is the documented substitute (the same
// Thread.yield() checkpoint as async-frame-capture).
//
// The output is identical to the cp3, JS, Python and Go entries.

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

public class Main {
    private static final int ITER = 600000;
    private static final long MOD = 1000000007L;

    public static void main(String[] args) throws Exception {
        ExecutorService executor = Executors.newVirtualThreadPerTaskExecutor();
        try {
            long total = 0;
            for (long i = 0; i < ITER; i++) {
                StringBuilder sb = new StringBuilder(64);
                for (int j = 0; j < 64; j++) {
                    sb.append((char) (97 + ((i + 7L * j) % 26)));
                }
                String payload = sb.toString();
                long sumCodes = 0;
                for (int j = 0; j < payload.length(); j++) {
                    sumCodes += payload.charAt(j);
                }
                final long n = i;
                final String p = payload;
                final long sc = sumCodes;
                Future<Long> task = executor.submit(() -> {
                    Thread.yield();
                    Thread.yield();
                    Thread.yield();
                    if (n % 4096 == 0) {
                        Thread.yield();
                    }
                    return n + sc + p.length();
                });
                long contribution = task.get();
                total = (total + contribution) % MOD;
            }
            System.out.println(total);
        } finally {
            executor.shutdown();
        }
    }
}
