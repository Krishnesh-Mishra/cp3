// recursive-task-spawn (java entry) -- recursive async task tree.
//
// Tree (identical in every entry): FANOUT=3, DEPTH=10 (levels 0..10,
// 88573 nodes). Root is node(0, 0); the children of node(depth, index)
// are node(depth+1, index*FANOUT + k + 1) for k = 0, 1, 2.
//
// node(depth, index):
//   Thread.yield()                 // yield checkpoint, before anything else
//   if (cancelled.get()) return 0; // cooperative token, checked at the yield
//   own = (index * 31 + depth) % MOD;
//   if (depth == DEPTH) return own;
//   spawn FANOUT child virtual-thread tasks concurrently, join all futures
//   return (own + sum(children)) % MOD;
//
// Phase A runs with the token clear. Phase B sets the token before the
// root task starts, so the root alone visits the checkpoint, returns 0
// and spawns nothing. Java 21 virtual threads provide the lightweight
// task fan-out (the async-fanout precedent); Thread.yield() is the
// zero-delay yield in the same checkpoint position. Output is identical
// in every entry; see ../README.md.

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.atomic.AtomicBoolean;

public class Main {
    private static final int FANOUT = 3;
    private static final int DEPTH = 10;
    private static final long MOD = 1000000007L;

    private static final AtomicBoolean cancelled = new AtomicBoolean(false);
    private static final ExecutorService executor =
            Executors.newVirtualThreadPerTaskExecutor();

    private static long node(long depth, long index)
            throws InterruptedException, ExecutionException {
        Thread.yield();
        if (cancelled.get()) {
            return 0;
        }
        long own = (index * 31 + depth) % MOD;
        if (depth >= DEPTH) {
            return own;
        }
        List<Future<Long>> futures = new ArrayList<>(FANOUT);
        for (int k = 0; k < FANOUT; k++) {
            final long childDepth = depth + 1;
            final long childIndex = index * FANOUT + k + 1;
            futures.add(executor.submit(() -> node(childDepth, childIndex)));
        }
        long sum = own;
        for (Future<Long> future : futures) {
            sum = (sum + future.get()) % MOD;
        }
        return sum;
    }

    public static void main(String[] args)
            throws InterruptedException, ExecutionException {
        try {
            long phaseA = node(0, 0);
            cancelled.set(true);
            long phaseB = node(0, 0);
            System.out.println("phaseA=" + phaseA);
            System.out.println("phaseB=" + phaseB);
        } finally {
            executor.shutdown();
        }
    }
}
