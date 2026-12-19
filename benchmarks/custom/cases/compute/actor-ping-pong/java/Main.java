// actor-ping-pong (java entry) -- two actors exchanging messages.
//
// Pong runs on a virtual thread; ping is main. The two directions are
// a rendezvous slot pair: two SynchronousQueue<Long> handoffs, toPong
// (ping -> pong) and toPing (pong -> ping) -- a put rendezvouses with
// the matching take, which enforces the strict alternation directly:
// ping cannot send round r+1 until pong has taken round r and ping
// has taken the reply. Same workload and same output as every other
// entry (see the task README).

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.SynchronousQueue;

public class Main {
    private static final long ROUNDS = 750000;
    private static final long MOD = 1000000007L;

    private static final SynchronousQueue<Long> toPong = new SynchronousQueue<>();
    private static final SynchronousQueue<Long> toPing = new SynchronousQueue<>();

    private static void pong() throws InterruptedException {
        for (long i = 0; i < ROUNDS; i++) {
            long v = toPong.take();
            toPing.put(v + 1);
        }
    }

    public static void main(String[] args) throws Exception {
        ExecutorService executor = Executors.newVirtualThreadPerTaskExecutor();
        try {
            Future<?> pongDone = executor.submit(() -> {
                pong();
                return null;
            });

            long acc = 0;
            long last = 0;
            for (long r = 0; r < ROUNDS; r++) {
                toPong.put(r);
                long reply = toPing.take();
                acc = (acc + reply) % MOD;
                last = reply;
            }
            pongDone.get();
            System.out.println(acc);
            System.out.println(last);
        } finally {
            executor.shutdown();
        }
    }
}
