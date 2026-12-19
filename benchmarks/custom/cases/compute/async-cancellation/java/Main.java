// async-cancellation (java entry) -- 50,000 async tasks; every even task is
// interrupted after all tasks have started, and every task runs its cleanup.
//
// Task n waits BASE_DELAY_MS + (n % 20) ms, then adds n to firedSum. The
// main thread starts all 50,000 virtual threads, opens a start gate so no
// task begins its wait before every task exists (the async-fanout pattern),
// yields once, then interrupts every even n. A task whose sleep is
// interrupted counts `cancelled`; every task counts `finallyCount` from its
// finally block on the way out. Identical constants, task structure and
// output in every entry; see ../README.md.
//
// Mechanism difference (stated, not hidden): Java has no per-task abort
// signal wired into a timer, so cancellation is Thread.interrupt() on a
// virtual thread parked in Thread.sleep. The gate keeps the launch phase
// from letting early timers fire before the interrupt phase, matching the
// "launch all, yield once, then cancel" shape of the other entries.

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.atomic.AtomicLong;

public class Main {
    private static final int N = 50000;
    private static final long BASE_DELAY_MS = 500L;

    public static void main(String[] args) throws Exception {
        AtomicLong firedSum = new AtomicLong();
        AtomicLong cancelled = new AtomicLong();
        AtomicLong finallyCount = new AtomicLong();
        CountDownLatch gate = new CountDownLatch(1);

        Thread[] threads = new Thread[N];
        for (int n = 0; n < N; n++) {
            final int taskN = n;
            threads[n] = Thread.ofVirtual().start(() -> {
                try {
                    gate.await();
                    Thread.sleep(BASE_DELAY_MS + (taskN % 20));
                    firedSum.addAndGet(taskN);
                } catch (InterruptedException e) {
                    cancelled.incrementAndGet();
                } finally {
                    finallyCount.incrementAndGet();
                }
            });
        }

        gate.countDown();

        // Yield once so launched tasks get to run, then interrupt evens.
        Thread.yield();
        for (int n = 0; n < N; n += 2) {
            threads[n].interrupt();
        }

        for (Thread thread : threads) {
            thread.join();
        }

        System.out.println("fired_sum=" + firedSum.get());
        System.out.println("cancelled=" + cancelled.get());
        System.out.println("finally=" + finallyCount.get());
    }
}
