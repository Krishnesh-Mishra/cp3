// promise-chain (java entry) -- a 2,000,000-link CompletableFuture chain.
//
// Build: javac -d . Main.java
// Run:   java Main
//
// Start from an already-completed future; every link is one thenApply stage
// whose function takes the previous value v, counts one side-effect
// increment, and returns v + 1. thenApply is called CHAIN times in one loop;
// join() on the tail awaits the final value.
//
// The output is identical to every other language entry (see ../README.md).

import java.util.concurrent.CompletableFuture;
import java.util.concurrent.atomic.AtomicLong;

public class Main {
    private static final long CHAIN = 2000000L;

    public static void main(String[] args) {
        AtomicLong side = new AtomicLong(0);

        CompletableFuture<Long> p = CompletableFuture.completedFuture(0L);
        for (long i = 0; i < CHAIN; i++) {
            p = p.thenApply(v -> {
                side.incrementAndGet();
                return v + 1;
            });
        }

        long result = p.join();

        System.out.println("final=" + result);
        System.out.println("side=" + side.get());
    }
}
