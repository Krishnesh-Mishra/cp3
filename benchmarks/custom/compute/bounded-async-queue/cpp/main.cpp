// bounded-async-queue (cpp entry) -- a hand-written bounded queue with
// backpressure over blocking threads (C++ std has no async runtime, so
// suspension is a thread park on a condition variable). Four producers
// each put PER_PRODUCER items (value p * PER_PRODUCER + i, so
// 0..999,999 exactly once) into a circular buffer of CAP slots; a
// producer whose put finds the buffer full waits on notFull until a
// consumer frees a slot. Two consumers take items until the queue is
// closed and drained, folding a local count and sum each. The last
// producer to finish closes the queue. No sleeps: queue throughput is
// the measure.
//
// Same workload and same output as every other language entry (see the
// task README).

#include <atomic>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

const long long CAP = 64;
const long long PRODUCERS = 4;
const long long PER_PRODUCER = 250000;
const long long CONSUMERS = 2;

class BoundedQueue {
    std::mutex mutex;
    std::condition_variable notFull;
    std::condition_variable notEmpty;
    std::vector<long long> buf;
    long long head = 0;
    long long count = 0;
    bool closed = false;

public:
    BoundedQueue() : buf(CAP, 0) {}

    void put(long long v) {
        std::unique_lock<std::mutex> lock(mutex);
        while (count == CAP) {
            notFull.wait(lock);
        }
        buf[(head + count) % CAP] = v;
        count = count + 1;
        lock.unlock();
        notEmpty.notify_one();
    }

    long long take() {
        std::unique_lock<std::mutex> lock(mutex);
        while (count == 0) {
            if (closed) return -1;
            notEmpty.wait(lock);
        }
        long long v = buf[head];
        head = (head + 1) % CAP;
        count = count - 1;
        lock.unlock();
        notFull.notify_one();
        return v;
    }

    void close() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            closed = true;
        }
        notEmpty.notify_all();
    }
};

static void produce(BoundedQueue& queue, std::atomic<long long>& producersDone, long long p) {
    for (long long i = 0; i < PER_PRODUCER; ++i) {
        queue.put(p * PER_PRODUCER + i);
    }
    if (producersDone.fetch_add(1) + 1 == PRODUCERS) {
        queue.close();
    }
}

static void consume(BoundedQueue& queue, long long c,
                    std::vector<long long>& counts, std::vector<long long>& sums) {
    long long count = 0;
    long long sum = 0;
    while (true) {
        long long v = queue.take();
        if (v < 0) break;
        count = count + 1;
        sum = sum + v;
    }
    counts[c] = count;
    sums[c] = sum;
}

int main() {
    BoundedQueue queue;
    std::atomic<long long> producersDone(0);
    std::vector<long long> counts(CONSUMERS, 0);
    std::vector<long long> sums(CONSUMERS, 0);

    std::vector<std::thread> pool;
    for (long long c = 0; c < CONSUMERS; ++c) {
        pool.emplace_back(consume, std::ref(queue), c, std::ref(counts), std::ref(sums));
    }
    for (long long p = 0; p < PRODUCERS; ++p) {
        pool.emplace_back(produce, std::ref(queue), std::ref(producersDone), p);
    }
    for (auto& worker : pool) worker.join();

    long long totalCount = 0;
    long long totalSum = 0;
    for (long long c = 0; c < CONSUMERS; ++c) {
        totalCount = totalCount + counts[c];
        totalSum = totalSum + sums[c];
    }
    std::cout << totalCount << '\n' << totalSum << '\n';
    return 0;
}
