// async-frame-capture (java entry) -- 80,000 concurrent virtual-thread
// tasks, each retaining a payload object across two yield points.
//
// Task i builds a Payload (a=i, b=(i*31)%1000, arr=[i..i+15],
// s=32 chars (char)(97+((i+7*j)%26))), yields twice with Thread.yield()
// (Java's zero-delay yield), then returns
// a+b+sum(arr)+sum(char codes of s). All tasks are submitted first
// (parked on a start gate main opens after the submit loop, the
// async-fanout Java pattern), joined by Future.get() in index order, and
// folded by index: total=(total*31+v)%1000003.
//
// The output is identical to the cp3, JS, Python and Go entries.

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

public class Main {
    private static final int FRAMES = 80000;
    private static final long MOD = 1000003L;

    static class Payload {
        long a;
        long b;
        long[] arr;
        String s;

        Payload(long i) {
            this.a = i;
            this.b = (i * 31) % 1000;
            this.arr = new long[16];
            for (int k = 0; k < 16; k++) {
                this.arr[k] = i + k;
            }
            StringBuilder sb = new StringBuilder(32);
            for (int j = 0; j < 32; j++) {
                sb.append((char) (97 + ((i + 7L * j) % 26)));
            }
            this.s = sb.toString();
        }
    }

    public static void main(String[] args) throws Exception {
        ExecutorService executor = Executors.newVirtualThreadPerTaskExecutor();
        CountDownLatch gate = new CountDownLatch(1);
        List<Future<Long>> futures = new ArrayList<>(FRAMES);
        try {
            for (int i = 0; i < FRAMES; i++) {
                final long n = i;
                futures.add(executor.submit(() -> {
                    gate.await();
                    Payload payload = new Payload(n);
                    Thread.yield();
                    Thread.yield();
                    long total = payload.a + payload.b;
                    for (long v : payload.arr) {
                        total += v;
                    }
                    for (int j = 0; j < payload.s.length(); j++) {
                        total += payload.s.charAt(j);
                    }
                    return total;
                }));
            }
            gate.countDown();

            long folded = 0;
            for (Future<Long> future : futures) {
                folded = (folded * 31 + future.get()) % MOD;
            }
            System.out.println(folded);
        } finally {
            executor.shutdown();
        }
    }
}
