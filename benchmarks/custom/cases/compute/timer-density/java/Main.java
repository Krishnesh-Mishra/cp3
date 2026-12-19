// timer-density (java entry) -- register 200,000 timers, cancel every third
// one immediately, then drain until every timer has either fired or been
// cancelled and print how many fired and the sum of their indices.
//
// Timer n (0-based) gets delay 300 + ((n * 7919) % 200) ms, i.e. 300-499 ms,
// so the immediate cancel(false) in the same loop iteration always wins the
// race against firing. Identical constants, cancel rule and output line in
// every language entry; see ../README.md.
//
// Mechanism difference (stated, not hidden): there is no single-threaded
// event loop here. A ScheduledThreadPoolExecutor keeps the 200,000 one-shot
// tasks in its DelayQueue and runs due callbacks on pool worker threads
// (4 here, a fixed pool so the row is reproducible across machines);
// callbacks therefore execute concurrently and update the counters
// atomically. The js/python/cp3 entries run callbacks serially on one
// event-loop thread, and Go runs each fired callback on its own goroutine.

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ScheduledFuture;
import java.util.concurrent.ScheduledThreadPoolExecutor;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicLong;

public class Main {
    private static final int TIMER_COUNT = 200000;
    private static final int POOL_THREADS = 4;

    public static void main(String[] args) throws Exception {
        ScheduledThreadPoolExecutor executor = new ScheduledThreadPoolExecutor(POOL_THREADS);
        try {
            AtomicLong fired = new AtomicLong();
            AtomicLong sum = new AtomicLong();
            // Every scheduled timer counts this latch down exactly once:
            // fired timers from their callback, successfully cancelled
            // timers from the registering thread below.
            CountDownLatch drained = new CountDownLatch(TIMER_COUNT);

            for (int n = 0; n < TIMER_COUNT; n++) {
                final int value = n;
                long delayMs = 300L + ((value * 7919L) % 200L);
                ScheduledFuture<?> future = executor.schedule(() -> {
                    fired.incrementAndGet();
                    sum.addAndGet(value);
                    drained.countDown();
                }, delayMs, TimeUnit.MILLISECONDS);
                if (value % 3 == 0) {
                    // cancel returns false only when the task is already
                    // running (it then counts the latch down itself); at
                    // a >=300 ms delay the immediate cancel always wins.
                    if (future.cancel(false)) {
                        drained.countDown();
                    }
                }
            }

            drained.await();
            System.out.println("fired=" + fired.get() + " sum=" + sum.get());
        } finally {
            executor.shutdown();
        }
    }
}
