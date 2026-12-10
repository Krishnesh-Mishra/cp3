import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

public class Main {
    static final int SUBS = 2000;
    static final int BROADCASTS = 15;
    static final int PAYLOAD_LEN = 1024;
    static final long MOD = 1000000007L;

    interface Subscriber {
        void onEvent(String payload);
    }

    // Java lambdas capture effectively-final values only, so the shared
    // mutable totals live in cells (the callback-emitter Java spelling).
    static final class Cell {
        long value;
    }

    public static void main(String[] args) throws Exception {
        Cell total = new Cell();
        Cell invocations = new Cell();

        StringBuilder builder = new StringBuilder(PAYLOAD_LEN);
        for (int i = 0; i < PAYLOAD_LEN; i++) {
            builder.append((char) (32 + ((i * 37) % 95)));
        }
        String payload = builder.toString();

        List<Subscriber> subscribers = new ArrayList<>(SUBS);
        for (int s = 0; s < SUBS; s++) {
            final int id = s;
            subscribers.add(p -> {
                long h = 0;
                for (int i = 0; i < p.length(); i++) {
                    h = (h * 31 + p.charAt(i)) % MOD;
                }
                total.value = (total.value * 31 + h + id) % MOD;
                invocations.value++;
            });
        }

        // Java has no async functions: each broadcast invocation runs the
        // subscriber on its own virtual thread and the main thread joins
        // its Future before the next invocation, which is the sequential
        // await-equivalent used by the async-fanout Java entry.
        ExecutorService executor = Executors.newVirtualThreadPerTaskExecutor();
        try {
            for (int b = 0; b < BROADCASTS; b++) {
                for (int s = 0; s < SUBS; s++) {
                    final Subscriber subscriber = subscribers.get(s);
                    Future<?> future = executor.submit(() -> {
                        subscriber.onEvent(payload);
                        return null;
                    });
                    future.get();
                }
            }
        } finally {
            executor.shutdown();
        }

        System.out.println(invocations.value);
        System.out.println(total.value);
    }
}
