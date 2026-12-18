// =============================================================================
// src/runtime/tests/promise_test.cpp - Promise chaining, the coroutine `await`
// bridge, and event-loop ordering (cp3/async/promise.hpp + cp3/async/eventloop.hpp).
//
// Covers DECISIONS D40 (resolve/reject), D41 (awaitValue passthrough),
// D42 (chaining/flattening) and the microtask-vs-timer ordering contract.
// =============================================================================
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "cp3/core/cycle.hpp"
#include "cp3/core/error.hpp"
#include "cp3/async/eventloop.hpp"
#include "cp3/async/promise.hpp"
#include "harness.hpp"

using cp3::runtime::awaitValue;
using cp3::runtime::Promise;
using cp3::runtime::runEventLoop;
using cp3::runtime::sleep;
using cp3::runtime::Thrown;
using cp3::runtime::withResolvers;

namespace {

// A coroutine whose awaited value is already settled (resumes synchronously).
Promise<int> asyncSum(int a, int b) {
    const int x = co_await awaitValue(Promise<int>::resolve(a));
    co_return x + b;
}

// A coroutine that really suspends: it awaits a timer.
Promise<int> asyncSleepy(int milliseconds) {
    co_await awaitValue(::cp3::runtime::sleep(milliseconds));
    co_return 123;
}

// `await` on a non-Promise yields the value itself (DECISIONS D41).
Promise<int> asyncPlain(int seed) {
    const int v = co_await awaitValue(seed + 1);
    co_return v;
}

void testResolveThen() {
    int observed = 0;
    Promise<int> promise = Promise<int>::resolve(21);
    promise.then([&observed](int v) { observed = v * 2; });
    runEventLoop();
    CP3_CHECK_EQ(observed, 42);
}

void testThenFlattening() {
    int observed = 0;
    Promise<int> promise = Promise<int>::resolve(5);
    promise.then([&observed](int v) { return Promise<int>::resolve(v + 1); })
        .then([&observed](int v) { observed = v; });
    runEventLoop();
    CP3_CHECK_EQ(observed, 6);
}

void testCatchError() {
    int observed = 0;
    Promise<int> promise = Promise<int>::reject(Thrown::make(std::string("boom")));
    promise
        .catchError([&observed](const Thrown& reason) {
            observed = static_cast<int>(reason.getOrThrow<std::string>().size());
            return 7;
        })
        .then([&observed](int v) { observed += v; });
    runEventLoop();
    CP3_CHECK_EQ(observed, 11);  // 4 ("boom".size()) + 7
}

void testErrorPropagation() {
    std::string message;
    Promise<int> promise = Promise<int>::resolve(1);
    promise
        .then([](int) -> int { throw std::runtime_error("kaboom"); })
        .catchError([&message](const Thrown& reason) {
            message = reason.getOrThrow<std::string>();
            return 0;
        });
    runEventLoop();
    CP3_CHECK_EQ(message, std::string("kaboom"));
}

void testFinally() {
    bool ran = false;
    int observed = 0;
    Promise<int> promise = Promise<int>::resolve(9);
    promise.finally([&ran]() { ran = true; }).then([&observed](int v) { observed = v; });
    runEventLoop();
    CP3_CHECK(ran);
    CP3_CHECK_EQ(observed, 9);
}

// JS hands the value to a handler that declares no parameters and the handler
// simply ignores it (`g().then(() => …)`, M2-PLAN bug 7); the ABI adapts the
// arity in `detail::invokeHandler` instead of failing in `HandlerResult`.
void testNullaryHandlers() {
    int thenRan = 0;
    Promise<int>::resolve(3).then([&thenRan]() { ++thenRan; });
    runEventLoop();
    CP3_CHECK_EQ(thenRan, 1);

    int catchRan = 0;
    Promise<int>::reject(Thrown::make(std::string("boom")))
        .catchError([&catchRan]() { ++catchRan; });
    runEventLoop();
    CP3_CHECK_EQ(catchRan, 1);
}

void testPromiseVoid() {
    bool done = false;
    Promise<void>::resolve().then([&done]() { done = true; });
    runEventLoop();
    CP3_CHECK(done);
}

void testCoroutines() {
    int syncResult = 0;
    asyncSum(2, 3).then([&syncResult](int v) { syncResult = v; });
    runEventLoop();
    CP3_CHECK_EQ(syncResult, 5);

    int plainResult = 0;
    asyncPlain(10).then([&plainResult](int v) { plainResult = v; });
    runEventLoop();
    CP3_CHECK_EQ(plainResult, 11);

    int sleepyResult = 0;
    asyncSleepy(1).then([&sleepyResult](int v) { sleepyResult = v; });
    runEventLoop();
    CP3_CHECK_EQ(sleepyResult, 123);
}

void testMicrotasksBeforeTimers() {
    std::string order;
    ::cp3::runtime::sleep(0).then([&order]() { order += 'T'; });
    Promise<void>::resolve().then([&order]() { order += 'A'; });
    Promise<void>::resolve().then([&order]() { order += 'B'; });
    runEventLoop();
    CP3_CHECK_EQ(order, std::string("ABT"));
}

struct LoopCycle : cp3::runtime::CycleObject {
    cp3::runtime::CycleRef<LoopCycle> next;

    void cp3_cycle_visit(cp3::runtime::CycleCollector& collector) override {
        collector.visitEdge(next);
    }
};

void testReadyTaskReleasesCycleAfterMicrotasks() {
    using namespace cp3::runtime;
    EventLoop loop;
    auto cycle = CycleRef<LoopCycle>::make(1);
    cycle->next = cycle;
    CycleWeakRef<LoopCycle> observer(cycle);
    std::string order;
    loop.postFromThread([&, owner = std::move(cycle)] {
        CP3_CHECK(observer.lock() == owner);
        order += 'A';
        loop.post([&] {
            CP3_CHECK(observer.lock());
            order += 'M';
        });
    });
    loop.postFromThread([&] {
        CP3_CHECK(!observer.lock());
        order += 'B';
    });
    loop.run();
    CP3_CHECK_EQ(order, std::string("AMB"));
    CycleCollector::current().drain();
}

void testExternalPollReleasesCycleAfterMicrotasks() {
    using namespace cp3::runtime;
    EventLoop loop;
    CycleWeakRef<LoopCycle> observer;
    std::string order;
    loop.setExternalSource([&] {
        if (!order.empty()) return false;
        auto cycle = CycleRef<LoopCycle>::make(1);
        cycle->next = cycle;
        observer = CycleWeakRef<LoopCycle>(cycle);
        order += 'P';
        loop.post([&] {
            CP3_CHECK(observer.lock());
            order += 'M';
            loop.addTimer(0, [&] {
                CP3_CHECK(!observer.lock());
                order += 'T';
            });
        });
        return true;
    }, {}, {});
    loop.run();
    CP3_CHECK_EQ(order, std::string("PMT"));
    CycleCollector::current().drain();
}

void testTimerReleasesCycleBeforeNextTimer() {
    using namespace cp3::runtime;
    EventLoop loop;
    CycleWeakRef<LoopCycle> observer;
    loop.addTimer(0, [&] {
        auto cycle = CycleRef<LoopCycle>::make(1);
        cycle->next = cycle;
        observer = CycleWeakRef<LoopCycle>(cycle);
        loop.addTimer(0, [&] { CP3_CHECK(!observer.lock()); });
    });
    loop.run();
    CycleCollector::current().drain();
}

void testIdleLoopFinishesPausedTrial() {
    using namespace cp3::runtime;
    auto& collector = CycleCollector::current();
    collector.setBudget(1, 1000000);
    EventLoop loop;
    CycleWeakRef<LoopCycle> observer;
    loop.addTimer(0, [&] {
        std::vector<CycleRef<LoopCycle>> ring;
        for (int i = 0; i < 12; ++i) ring.push_back(CycleRef<LoopCycle>::make(1));
        for (std::size_t i = 0; i < ring.size(); ++i) {
            ring[i]->next = ring[(i + 1) % ring.size()];
        }
        observer = CycleWeakRef<LoopCycle>(ring.front());
    });
    loop.run();
    CP3_CHECK(!observer.lock());
    collector.drain();
    collector.setBudget(CycleCollector::kMaxVisitedPerTick,
                        CycleCollector::kMaxMicrosPerTick);
}

void testCancellingLargeTimerQueue() {
    cp3::runtime::EventLoop loop;
    std::vector<cp3::runtime::EventLoop::TimerId> ids;
    std::vector<int> fired;
    for (int i = 0; i < 256; ++i) {
        ids.push_back(loop.addTimer(-1000, [&fired, i] { fired.push_back(i); }));
    }
    for (std::size_t i = 0; i < ids.size(); i += 2) {
        CP3_CHECK(loop.cancelTimer(ids[i]));
    }
    CP3_CHECK(!loop.cancelTimer(ids.front()));
    const auto added = loop.addTimer(-1000, [&fired] { fired.push_back(-1); });
    CP3_CHECK(loop.cancelTimer(added));
    loop.addTimer(-1000, [&fired] { fired.push_back(256); });
    loop.run();

    std::vector<int> expected;
    for (int i = 1; i < 256; i += 2) expected.push_back(i);
    expected.push_back(256);
    CP3_CHECK(fired == expected);
}

void testIntervalReleasesCaptures() {
    auto value = std::make_shared<int>(42);
    const std::weak_ptr<int> retained = value;
    const auto handle = cp3::runtime::setInterval([value] {}, 10000);
    value.reset();
    CP3_CHECK(!retained.expired());
    cp3::runtime::clearInterval(handle);
    CP3_CHECK(retained.expired());
}

void testMoveOnlyPromiseHandlers() {
    int observed = 0;
    Promise<int> source = Promise<int>::pending();
    source.then([value = std::make_unique<int>(12)](int input) {
              return input + *value;
          })
        .then([&observed](int result) { observed = result; });
    source.fulfill(30);
    CP3_CHECK_EQ(observed, 0);
    runEventLoop();
    CP3_CHECK_EQ(observed, 42);
}

void testContinuationGrowthAndReuse() {
    using cp3::runtime::detail::ContinuationKind;
    using cp3::runtime::detail::ContinuationList;
    cp3::runtime::EventLoop loop;
    ContinuationList list;
    std::vector<int> seen;
    for (int i = 0; i < 34; ++i) {
        list.push_back([&, i] { seen.push_back(i); },
                       i % 2 ? ContinuationKind::Rejected : ContinuationKind::Both);
    }
    ContinuationList moved(std::move(list));
    CP3_CHECK(list.empty());
    CP3_CHECK(moved.hasRejectedObserver());
    moved.drainTo(loop, true);
    CP3_CHECK(moved.empty());
    loop.run();
    CP3_CHECK_EQ(seen.size(), 17U);
    for (int i = 0; i < 17; ++i) CP3_CHECK_EQ(seen.at(i), i * 2);
    moved.push_back([] {}, ContinuationKind::Fulfilled);
    moved.push_back([] {}, ContinuationKind::Fulfilled);
    CP3_CHECK(!moved.hasRejectedObserver());
    moved.clear();
    moved.push_back([&] { seen.push_back(91); }, ContinuationKind::Rejected);
    moved.push_back([&] { seen.push_back(92); }, ContinuationKind::Both);
    list = std::move(moved);
    list.drainTo(loop, false);
    loop.run();
    CP3_CHECK_EQ(seen.at(17), 91);
    CP3_CHECK_EQ(seen.at(18), 92);
}

void testResolverCopiesShareSettlement() {
    auto [promise, resolve, reject] = [] {
        const auto resolvers = withResolvers<int>();
        return resolvers;
    }();
    const auto copy = resolve;
    std::function<void(int)> detached = copy;
    detached(41);
    resolve(42);
    reject(std::make_shared<cp3::Error>("ignored"));
    CP3_CHECK(promise.fulfilled());
    CP3_CHECK_EQ(promise.value(), 41);

    const auto voidResolvers = withResolvers<void>();
    const auto rejectVoid = voidResolvers.reject;
    const auto reason = std::make_shared<cp3::Error>("first rejection");
    voidResolvers.promise.catchError([](const Thrown&) {});
    const auto alias = voidResolvers.promise;
    rejectVoid(reason);
    voidResolvers.resolve();
    CP3_CHECK(voidResolvers.promise.rejected());
    CP3_CHECK(alias.reason().asError() == reason);
    CP3_CHECK(&alias.reason() == &voidResolvers.promise.reason());
    CP3_CHECK_EQ(voidResolvers.promise.reason().asError()->message, reason->message);
    runEventLoop();
}

}  // namespace

int main() {
    testResolveThen();
    testThenFlattening();
    testCatchError();
    testErrorPropagation();
    testFinally();
    testNullaryHandlers();
    testPromiseVoid();
    testCoroutines();
    testMicrotasksBeforeTimers();
    // The first cycle is created inside a timer, after the loop starts.
    testTimerReleasesCycleBeforeNextTimer();
    testReadyTaskReleasesCycleAfterMicrotasks();
    testExternalPollReleasesCycleAfterMicrotasks();
    testIdleLoopFinishesPausedTrial();
    testCancellingLargeTimerQueue();
    testIntervalReleasesCaptures();
    testMoveOnlyPromiseHandlers();
    testContinuationGrowthAndReuse();
    testResolverCopiesShareSettlement();
    return cp3test::summary("promise_test");
}
