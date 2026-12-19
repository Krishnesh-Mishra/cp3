// worker-transfer (java entry) -- 4 persistent platform threads, each
// with its own BlockingQueue inbox/outbox pair; echoes travel on the
// queues (see README).
//
// Build: javac -d . Main.java
// Run:   java -cp . Main
import java.util.concurrent.BlockingQueue;
import java.util.concurrent.LinkedBlockingQueue;

public class Main {
    private static final int WORKERS = 4;
    private static final int ROUNDS = 800;
    private static final long MOD = 1000003L;

    static final class Inner {
        final long[] values;
        Inner(long[] values) { this.values = values; }
    }

    static final class Msg {
        final long id;
        final long kind;
        final String text;
        final Inner inner;
        Msg(long id, long kind, String text, Inner inner) {
            this.id = id;
            this.kind = kind;
            this.text = text;
            this.inner = inner;
        }
    }

    static final class EchoWorker implements Runnable {
        final BlockingQueue<Msg> inbox = new LinkedBlockingQueue<>();
        final BlockingQueue<Msg> outbox = new LinkedBlockingQueue<>();

        @Override
        public void run() {
            try {
                for (;;) {
                    Msg msg = inbox.take();
                    if (msg.kind < 0) break;
                    outbox.put(msg);
                }
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
    }

    static Msg makeMsg(long t) {
        long kind = t % 3;
        if (kind == 1) {
            long[] values = new long[1024];
            for (int i = 0; i < values.length; i++) {
                values[i] = (i * 37L + t * 101) % 10007;
            }
            return new Msg(t, kind, "", new Inner(values));
        }
        int n = kind == 0 ? 65536 : 32768;
        StringBuilder text = new StringBuilder(n);
        for (int i = 0; i < n; i++) {
            long code = kind == 0 ? 97 + ((i * 7L + t * 13) % 26)
                                   : 33 + ((i * 31L + t * 17) % 94);
            text.append((char) code);
        }
        return new Msg(t, kind, text.toString(), new Inner(new long[0]));
    }

    static long fold(Msg reply, long total) {
        total = (total * 31 + reply.kind) % MOD;
        long length, first, last, s = 0;
        if (reply.kind == 1) {
            long[] seq = reply.inner.values;
            length = seq.length;
            first = seq[0];
            last = seq[seq.length - 1];
            for (long v : seq) s += v;
        } else {
            length = reply.text.length();
            first = reply.text.charAt(0);
            last = reply.text.charAt(reply.text.length() - 1);
            for (int i = 0; i < reply.text.length(); i++) s += reply.text.charAt(i);
        }
        total = (total * 31 + length) % MOD;
        total = (total * 31 + first) % MOD;
        total = (total * 31 + last) % MOD;
        total = (total * 31 + (s % MOD)) % MOD;
        return total;
    }

    public static void main(String[] args) throws Exception {
        EchoWorker[] workers = new EchoWorker[WORKERS];
        Thread[] threads = new Thread[WORKERS];
        for (int w = 0; w < WORKERS; w++) {
            workers[w] = new EchoWorker();
            threads[w] = new Thread(workers[w]);
            threads[w].start();
        }

        long total = 0;
        try {
            for (int round = 0; round < ROUNDS; round++) {
                for (int w = 0; w < WORKERS; w++) {
                    workers[w].inbox.put(makeMsg((long) round * WORKERS + w));
                }
                for (int w = 0; w < WORKERS; w++) {
                    total = fold(workers[w].outbox.take(), total);
                }
            }
        } finally {
            for (int w = 0; w < WORKERS; w++) {
                workers[w].inbox.put(new Msg(-1, -1, "", new Inner(new long[0])));
            }
            for (Thread thread : threads) thread.join();
        }

        System.out.println(ROUNDS * WORKERS);
        System.out.println(total);
    }
}
