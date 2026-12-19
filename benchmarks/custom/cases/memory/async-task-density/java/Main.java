// async-task-density (java entry) -- 80,000 virtual-thread tasks
// suspended on one shared gate future, then released all at once.
//
// Task i builds a Payload (s=256 chars (char)(97+((i+7*j)%26)) for
// j=0..255, sumCodes=sum of the char codes of s), counts down the
// "arrived" latch, then blocks on the shared gate CompletableFuture
// with the payload, its index and sumCodes live in the suspended
// frame, then returns i + sumCodes + s.length(). Main submits all
// tasks, waits until every task has arrived (so all payloads exist),
// holds the gate uncompleted for 1500ms (the hold the suite RSS
// sampler catches), completes the gate, joins all futures by get(),
// and folds the contributions as a commutative sum mod 1000000007.
// Output is two lines: the joined count, then the sum.
//
// The output is identical to the cp3, JS, Python and Go entries.

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

public class Main {
    private static final int FRAMES = 80000;
    private static final long MOD = 1000000007L;

    static class Payload {
        long i;
        String s;
        long sumCodes;

        Payload(long i) {
            this.i = i;
            StringBuilder sb = new StringBuilder(256);
            for (int j = 0; j < 256; j++) {
                sb.append((char) (97 + ((i + 7L * j) % 26)));
            }
            this.s = sb.toString();
            this.sumCodes = 0;
            for (int j = 0; j < this.s.length(); j++) {
                this.sumCodes += this.s.charAt(j);
            }
        }
    }

    public static void main(String[] args) throws Exception {
        ExecutorService executor = Executors.newVirtualThreadPerTaskExecutor();
        CompletableFuture<Void> gate = new CompletableFuture<>();
        CountDownLatch arrived = new CountDownLatch(FRAMES);
        List<Future<Long>> futures = new ArrayList<>(FRAMES);
        try {
            for (int i = 0; i < FRAMES; i++) {
                final long n = i;
                futures.add(executor.submit(() -> {
                    Payload payload = new Payload(n);
                    arrived.countDown();
                    gate.get();
                    return payload.i + payload.sumCodes + payload.s.length();
                }));
            }
            arrived.await();

            Thread.sleep(1500);
            gate.complete(null);

            long total = 0;
            for (Future<Long> future : futures) {
                total = (total + future.get()) % MOD;
            }
            System.out.println(futures.size());
            System.out.println(total);
        } finally {
            executor.shutdown();
        }
    }
}
