#include <functional>
#include <iostream>
#include <utility>
#include <vector>

const long long LISTENERS = 20000;
const long long ROUNDS = 1000;
const long long MOD = 65521;

struct Emitter {
    std::vector<std::function<void(long long)>> lists[4];

    void on(int code, std::function<void(long long)> fn) {
        lists[code].push_back(std::move(fn));
    }

    void emit(int code, long long payload) {
        for (auto& fn : lists[code]) {
            fn(payload);
        }
    }
};

std::function<void(long long)> makeListener(long long k, long long& total) {
    return [k, &total](long long payload) {
        total = (total * 31 + (payload + k)) % MOD;
    };
}

int main() {
    Emitter emitter;
    long long total = 0;
    for (long long k = 0; k < LISTENERS; ++k) {
        int code = (int)(k % 4);
        emitter.on(code, makeListener(k, total));
    }
    for (long long r = 0; r < ROUNDS; ++r) {
        for (int code = 0; code < 4; ++code) {
            emitter.emit(code, r);
        }
    }
    std::cout << LISTENERS << '\n' << total << '\n';
}
