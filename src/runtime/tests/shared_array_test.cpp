#include <cstdint>
#include <limits>
#include <thread>
#include <vector>

#include "cp3/parallel/message_port.hpp"
#include "cp3/parallel/shared_array.hpp"
#include "harness.hpp"

using namespace cp3::runtime;

namespace {

static_assert(SharedInteger<std::int64_t>);
static_assert(!SharedInteger<bool>);
static_assert(!SharedInteger<double>);

template <class Exception, class Body>
bool throws(Body body) {
    try {
        body();
    } catch (const Exception&) {
        return true;
    }
    return false;
}

void testOperationsAndWrapping() {
    auto buffer = makeRef<AtomicSharedBuffer>(8);
    SharedArray<std::int32_t> signedView(buffer);
    SharedArray<std::uint32_t> unsignedView(buffer, 4, 1);
    CP3_CHECK_EQ(signedView.length(), 2u);
    CP3_CHECK_EQ(Atomics::load(signedView, 1), 0);
    constexpr auto max = std::numeric_limits<std::int32_t>::max();
    constexpr auto min = std::numeric_limits<std::int32_t>::min();
    CP3_CHECK_EQ(Atomics::store(signedView, 1, max), max);
    CP3_CHECK_EQ(Atomics::add(signedView, 1, 1), max);
    CP3_CHECK_EQ(Atomics::load(signedView, 1), min);
    CP3_CHECK_EQ(Atomics::load(unsignedView, 0), std::uint32_t{1} << 31);
    CP3_CHECK_EQ(Atomics::sub(signedView, 1, 1), min);
    CP3_CHECK_EQ(Atomics::exchange(signedView, 1, 3), max);
    CP3_CHECK_EQ(Atomics::compareExchange(signedView, 1, 2, 8), 3);
    CP3_CHECK_EQ(Atomics::compareExchange(signedView, 1, 3, 8), 3);
    CP3_CHECK_EQ(Atomics::bitOr(signedView, 1, 3), 8);
    CP3_CHECK_EQ(Atomics::bitAnd(signedView, 1, 9), 11);
    CP3_CHECK_EQ(Atomics::bitXor(signedView, 1, 1), 9);
    CP3_CHECK_EQ(Atomics::load(signedView, 1), 8);
}

void testValidation() {
    auto buffer = makeRef<AtomicSharedBuffer>(10);
    CP3_CHECK(throws<std::out_of_range>([&] { SharedArray<std::int32_t> view(buffer); }));
    CP3_CHECK(throws<std::out_of_range>([&] { SharedArray<std::int32_t> view(buffer, 1, 1); }));
    CP3_CHECK(throws<std::out_of_range>([&] { SharedArray<std::int32_t> view(buffer, 0, 3); }));
    SharedArray<std::int32_t> view(buffer, 0, 2);
    CP3_CHECK(throws<std::out_of_range>([&] { Atomics::load(view, view.length()); }));
    CP3_CHECK(throws<std::invalid_argument>([&] { SharedArray<std::int16_t> mixed(buffer); }));
}

void testSharedCounter() {
    auto buffer = makeRef<AtomicSharedBuffer>(sizeof(std::int64_t));
    auto alias = clone(buffer);
    CP3_CHECK_EQ(alias.get(), buffer.get());
    std::vector<std::thread> workers;
    constexpr int workerCount = 20;
    constexpr int iterations = 1000;
    for (int worker = 0; worker < workerCount; ++worker) {
        workers.emplace_back([handle = clone(buffer)] {
            SharedArray<std::int64_t> counter(handle);
            for (int i = 0; i < iterations; ++i) Atomics::add(counter, 0, 1);
        });
    }
    buffer.reset();
    for (auto& worker : workers) worker.join();
    CP3_CHECK_EQ(Atomics::load(SharedArray<std::int64_t>(alias), 0),
                 workerCount * iterations);
}

void testQueuedMessageRetainsBacking() {
    EventLoop loop;
    MessageChannel<Ref<AtomicSharedBuffer>> channel;
    auto buffer = makeRef<AtomicSharedBuffer>(4);
    const auto* original = buffer.get();
    Atomics::store(SharedArray<std::int32_t>(buffer), 0, 12);
    channel.port2.postMessage(buffer);
    auto weak = std::weak_ptr<AtomicSharedBuffer>(buffer);
    buffer.reset();
    CP3_CHECK(!weak.expired());
    channel.port1.onMessage(loop, [&](const Ref<AtomicSharedBuffer>& received) {
        CP3_CHECK_EQ(received.get(), original);
        CP3_CHECK_EQ(Atomics::load(SharedArray<std::int32_t>(received), 0), 12);
    });
    loop.runOnce();
    CP3_CHECK(weak.expired());
}

}  // namespace

int main() {
    testOperationsAndWrapping();
    testValidation();
    testSharedCounter();
    testQueuedMessageRetainsBacking();
    return cp3test::summary("shared_array_test");
}
