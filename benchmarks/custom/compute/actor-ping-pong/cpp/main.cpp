// actor-ping-pong (cpp entry) -- two actors exchanging messages.
//
// C++ std has no async runtime, so the actors are two threads and each
// direction is a one-slot rendezvous (mutex + condition_variable, full
// flag + value): toPong carries ping -> pong, toPing carries pong ->
// ping. A put waits while its slot is full, a take waits while its
// slot is empty; strict alternation means at most one message is in
// flight, so neither side ever blocks except to rendezvous with the
// other actor. Same workload and same output as every other entry
// (see the task README).

#include <condition_variable>
#include <iostream>
#include <mutex>
#include <thread>

const long long ROUNDS = 750000;
const long long MOD = 1000000007;

struct Slot {
    std::mutex mutex;
    std::condition_variable cv;
    bool full = false;
    long long value = 0;

    void put(long long v) {
        {
            std::unique_lock<std::mutex> lock(mutex);
            cv.wait(lock, [this] { return !full; });
            value = v;
            full = true;
        }
        cv.notify_one();
    }

    long long take() {
        long long v;
        {
            std::unique_lock<std::mutex> lock(mutex);
            cv.wait(lock, [this] { return full; });
            v = value;
            full = false;
        }
        cv.notify_one();
        return v;
    }
};

static void pong(Slot& toPong, Slot& toPing) {
    for (long long i = 0; i < ROUNDS; ++i) {
        long long v = toPong.take();
        toPing.put(v + 1);
    }
}

int main() {
    Slot toPong;
    Slot toPing;
    std::thread pongThread(pong, std::ref(toPong), std::ref(toPing));

    long long acc = 0;
    long long last = 0;
    for (long long r = 0; r < ROUNDS; ++r) {
        toPong.put(r);
        long long reply = toPing.take();
        acc = (acc + reply) % MOD;
        last = reply;
    }
    pongThread.join();

    std::cout << acc << '\n' << last << '\n';
    return 0;
}
