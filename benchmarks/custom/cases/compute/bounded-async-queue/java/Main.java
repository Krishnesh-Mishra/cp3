// bounded-async-queue (java entry) -- a hand-written bounded queue with
// backpressure over blocking threads (Java has no async runtime of its
// own here, so suspension is a thread park on wait/notifyAll; the
// ready-made ArrayBlockingQueue is not used, the queue below is written
// out like the others). Four producers each put PER_PRODUCER items
// (value p * PER_PRODUCER + i, so 0..999,999 exactly once) into a
// circular buffer of CAP slots; a producer whose put finds the buffer
// full waits until a consumer frees a slot. Two consumers take items
// until the queue is closed and drained, folding a local count and
// sum each. The last producer to finish closes the queue. No sleeps:
// queue throughput is the measure.
//
// Same workload and same output as every other language entry (see the
// task README).

import java.util.concurrent.atomic.AtomicLong;

public class Main {
    private static final long CAP = 64;
    private static final long PRODUCERS = 4;
    private static final long PER_PRODUCER = 250000;
    private static final long CONSUMERS = 2;

    static final class BoundedQueue {
        private final long[] buf = new long[(int) CAP];
        private long head;
        private long count;
        private boolean closed;

        synchronized void put(long v) {
            while (count == CAP) {
                waitQuietly();
            }
            buf[(int) ((head + count) % CAP)] = v;
            count = count + 1;
            notifyAll();
        }

        synchronized long take() {
            while (count == 0) {
                if (closed) return -1;
                waitQuietly();
            }
            long v = buf[(int) head];
            head = (head + 1) % CAP;
            count = count - 1;
            notifyAll();
            return v;
        }

        synchronized void close() {
            closed = true;
            notifyAll();
        }

        private void waitQuietly() {
            try {
                wait();
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                throw new RuntimeException(e);
            }
        }
    }

    private static void produce(BoundedQueue queue, AtomicLong producersDone, long p) {
        for (long i = 0; i < PER_PRODUCER; ++i) {
            queue.put(p * PER_PRODUCER + i);
        }
        if (producersDone.incrementAndGet() == PRODUCERS) {
            queue.close();
        }
    }

    private static void consume(BoundedQueue queue, long c, long[] counts, long[] sums) {
        long count = 0;
        long sum = 0;
        while (true) {
            long v = queue.take();
            if (v < 0) break;
            count = count + 1;
            sum = sum + v;
        }
        counts[(int) c] = count;
        sums[(int) c] = sum;
    }

    public static void main(String[] args) throws Exception {
        BoundedQueue queue = new BoundedQueue();
        AtomicLong producersDone = new AtomicLong(0);
        long[] counts = new long[(int) CONSUMERS];
        long[] sums = new long[(int) CONSUMERS];

        Thread[] workers = new Thread[(int) (CONSUMERS + PRODUCERS)];
        int next = 0;
        for (long c = 0; c < CONSUMERS; ++c) {
            final long consumer = c;
            workers[next++] = new Thread(() -> consume(queue, consumer, counts, sums));
        }
        for (long p = 0; p < PRODUCERS; ++p) {
            final long producer = p;
            workers[next++] = new Thread(() -> produce(queue, producersDone, producer));
        }
        for (Thread worker : workers) {
            worker.start();
        }
        for (Thread worker : workers) {
            worker.join();
        }

        long totalCount = 0;
        long totalSum = 0;
        for (long c = 0; c < CONSUMERS; ++c) {
            totalCount = totalCount + counts[(int) c];
            totalSum = totalSum + sums[(int) c];
        }
        System.out.println(totalCount);
        System.out.println(totalSum);
    }
}
