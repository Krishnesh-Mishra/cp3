// worker-transfer (cpp entry) -- 4 persistent std::threads with
// hand-rolled mutex/condition_variable queues (C++ std has no worker
// message surface; see README).
//
// Build: g++ -std=c++20 -O2 -o worker-transfer.exe main.cpp
// Run:   worker-transfer.exe
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

static constexpr long long WORKERS = 4;
static constexpr long long ROUNDS = 800;
static constexpr long long MOD = 1000003;

struct Inner {
    std::vector<long long> values;
};

struct Msg {
    long long id = 0;
    long long kind = 0;
    std::string text;
    Inner inner;
};

struct Worker {
    std::queue<Msg> inbox;
    std::queue<Msg> outbox;
    std::mutex inboxMutex;
    std::mutex outboxMutex;
    std::condition_variable inboxCv;
    std::condition_variable outboxCv;
    std::thread thread;

    void start() {
        thread = std::thread([this]() {
            for (;;) {
                Msg msg;
                {
                    std::unique_lock lock(inboxMutex);
                    inboxCv.wait(lock, [this]() { return !inbox.empty(); });
                    msg = std::move(inbox.front());
                    inbox.pop();
                }
                if (msg.kind < 0) break;
                {
                    std::lock_guard lock(outboxMutex);
                    outbox.push(std::move(msg));
                }
                outboxCv.notify_one();
            }
        });
    }

    void send(Msg msg) {
        {
            std::lock_guard lock(inboxMutex);
            inbox.push(std::move(msg));
        }
        inboxCv.notify_one();
    }

    Msg receive() {
        Msg msg;
        {
            std::unique_lock lock(outboxMutex);
            outboxCv.wait(lock, [this]() { return !outbox.empty(); });
            msg = std::move(outbox.front());
            outbox.pop();
        }
        return msg;
    }

    void stop() {
        Msg sentinel;
        sentinel.kind = -1;
        send(std::move(sentinel));
        if (thread.joinable()) thread.join();
    }
};

static Msg makeMsg(long long t) {
    Msg msg;
    msg.id = t;
    msg.kind = t % 3;
    if (msg.kind == 1) {
        msg.inner.values.reserve(1024);
        for (long long i = 0; i < 1024; ++i) {
            msg.inner.values.push_back((i * 37 + t * 101) % 10007);
        }
    } else {
        const long long n = msg.kind == 0 ? 65536 : 32768;
        msg.text.reserve(n);
        for (long long i = 0; i < n; ++i) {
            const long long code = msg.kind == 0 ? 97 + ((i * 7 + t * 13) % 26)
                                                  : 33 + ((i * 31 + t * 17) % 94);
            msg.text.push_back(static_cast<char>(code));
        }
    }
    return msg;
}

static long long fold(const Msg& reply, long long total) {
    total = (total * 31 + reply.kind) % MOD;
    long long length, first, last, s = 0;
    if (reply.kind == 1) {
        const auto& seq = reply.inner.values;
        length = static_cast<long long>(seq.size());
        first = seq.front();
        last = seq.back();
        for (long long v : seq) s += v;
    } else {
        length = static_cast<long long>(reply.text.size());
        first = static_cast<unsigned char>(reply.text.front());
        last = static_cast<unsigned char>(reply.text.back());
        for (unsigned char c : reply.text) s += c;
    }
    total = (total * 31 + length) % MOD;
    total = (total * 31 + first) % MOD;
    total = (total * 31 + last) % MOD;
    total = (total * 31 + (s % MOD)) % MOD;
    return total;
}

int main() {
    std::vector<Worker> workers(WORKERS);
    for (auto& worker : workers) worker.start();

    long long total = 0;
    for (long long round = 0; round < ROUNDS; ++round) {
        for (long long w = 0; w < WORKERS; ++w) {
            workers[w].send(makeMsg(round * WORKERS + w));
        }
        for (long long w = 0; w < WORKERS; ++w) {
            total = fold(workers[w].receive(), total);
        }
    }

    for (auto& worker : workers) worker.stop();
    std::cout << ROUNDS * WORKERS << '\n' << total << '\n';
    return 0;
}
