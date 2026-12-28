// =============================================================================
// src/runtime/tests/shared_resource_test.cpp - SharedResourcePhase 0 core
// (cp3/parallel/shared_resource.hpp): factory runs exactly once under
// concurrency, per-caller handles on one entry, destroy exactly once on the
// owner thread, op pins block destroy, factory failure rejects all waiters
// and retries, distinct (package,type,key) triples are independent, async
// factories publish from the owner loop, and same-key factory re-entry is
// rejected instead of deadlocking.
// =============================================================================
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "cp3/async/eventloop.hpp"
#include "cp3/async/promise.hpp"
#include "cp3/core/error.hpp"
#include "cp3/parallel/shared_resource.hpp"
#include "harness.hpp"

using cp3::runtime::EventLoop;
using cp3::runtime::getOrCreate;
using cp3::runtime::Promise;
using cp3::runtime::SharedResourceDigest;
using cp3::runtime::SharedResourceHandle;
using cp3::runtime::Thrown;

namespace {

struct Recorder {
    std::mutex mu;
    std::map<std::string, int> factoryByTag;
    int factoryCount = 0;
    int destroyCount = 0;
    int nextId = 0;
    int nativeDtorCount = 0;
    std::thread::id factoryThread;
    std::thread::id destroyThread;
    std::thread::id nativeDtorThread;

    void recordFactory(const std::string& tag) {
        std::lock_guard<std::mutex> lock(mu);
        ++factoryCount;
        ++factoryByTag[tag];
        factoryThread = std::this_thread::get_id();
    }
    int makeId() {
        std::lock_guard<std::mutex> lock(mu);
        return ++nextId;
    }
    void recordDestroy() {
        std::lock_guard<std::mutex> lock(mu);
        ++destroyCount;
        destroyThread = std::this_thread::get_id();
    }
    void recordNativeDtor() {
        std::lock_guard<std::mutex> lock(mu);
        ++nativeDtorCount;
        nativeDtorThread = std::this_thread::get_id();
    }
    int factories() {
        std::lock_guard<std::mutex> lock(mu);
        return factoryCount;
    }
    int factoriesFor(const std::string& tag) {
        std::lock_guard<std::mutex> lock(mu);
        auto it = factoryByTag.find(tag);
        return it == factoryByTag.end() ? 0 : it->second;
    }
    int destroys() {
        std::lock_guard<std::mutex> lock(mu);
        return destroyCount;
    }
    int nativeDtors() {
        std::lock_guard<std::mutex> lock(mu);
        return nativeDtorCount;
    }
    std::thread::id factoryTid() {
        std::lock_guard<std::mutex> lock(mu);
        return factoryThread;
    }
    std::thread::id destroyTid() {
        std::lock_guard<std::mutex> lock(mu);
        return destroyThread;
    }
    std::thread::id nativeDtorTid() {
        std::lock_guard<std::mutex> lock(mu);
        return nativeDtorThread;
    }
};

struct Native {
    int id = 0;
    std::string tag;
    std::shared_ptr<Recorder> rec;
    bool closed = false;
    ~Native() {
        if (rec) rec->recordNativeDtor();
    }
};

using NativePtr = std::shared_ptr<Native>;
using NativeHandle = SharedResourceHandle<NativePtr>;

NativePtr makeNative(const std::shared_ptr<Recorder>& rec, const std::string& tag) {
    auto native = std::make_shared<Native>();
    native->id = rec->makeId();
    native->tag = tag;
    native->rec = rec;
    return native;
}

auto makeDestroyer(std::shared_ptr<Recorder> rec) {
    return [rec](NativePtr& p) {
        rec->recordDestroy();
        if (p) p->closed = true;
    };
}

bool waitFor(const std::function<bool()>& pred, int timeoutMs = 3000) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (!pred()) {
        if (std::chrono::steady_clock::now() > deadline) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

// Pump THIS thread's loop (main or a spawned caller thread) until pred().
bool pumpUntil(const std::function<bool()>& pred, int timeoutMs = 5000) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (!pred()) {
        if (std::chrono::steady_clock::now() > deadline) return false;
        cp3::runtime::currentLoop().runOnce();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

struct AcquireOutcome {
    bool fulfilled = false;
    bool rejected = false;
    std::string error;
    std::optional<NativeHandle> handle;
};

template <class F, class D>
AcquireOutcome acquireMain(const std::string& pkg, const std::string& type,
                           const std::string& key, F&& factory, D&& destroyer) {
    AcquireOutcome out;
    auto p = getOrCreate<NativePtr>(pkg, type, key, std::forward<F>(factory),
                                     std::forward<D>(destroyer));
    p.then([&out](const NativeHandle& h) {
        out.handle = h;
        out.fulfilled = true;
    }).catchError([&out](const Thrown& reason) {
        out.rejected = true;
        out.error = reason.asError()->message;
    });
    if (!pumpUntil([&out] { return out.fulfilled || out.rejected; })) {
        out.error = "timeout";
    }
    return out;
}

template <class F>
AcquireOutcome acquireMainDefault(const std::string& pkg, const std::string& type,
                                  const std::string& key, F&& factory) {
    AcquireOutcome out;
    auto p = getOrCreate<NativePtr>(pkg, type, key, std::forward<F>(factory));
    p.then([&out](const NativeHandle& h) {
        out.handle = h;
        out.fulfilled = true;
    }).catchError([&out](const Thrown& reason) {
        out.rejected = true;
        out.error = reason.asError()->message;
    });
    if (!pumpUntil([&out] { return out.fulfilled || out.rejected; })) {
        out.error = "timeout";
    }
    return out;
}

std::string toHex(const std::array<std::uint8_t, 32>& bytes) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (std::uint8_t b : bytes) {
        out += digits[b >> 4];
        out += digits[b & 0xf];
    }
    return out;
}

void testDigestAndSha256() {
    static_assert(SharedResourceDigest{}.bytes.size() == 32);
    CP3_CHECK_EQ(toHex(cp3::runtime::detail::sharedResourceSha256("")),
                 std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca"
                             "495991b7852b855"));
    CP3_CHECK_EQ(toHex(cp3::runtime::detail::sharedResourceSha256("abc")),
                 std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb"
                             "410ff61f20015ad"));

    auto digest = cp3::runtime::sharedResourceDigest("pkg.a", "TypeA", "secret-key");
    CP3_CHECK_EQ(digest.bytes.size(), std::size_t{32});
    CP3_CHECK(digest == cp3::runtime::sharedResourceDigest("pkg.a", "TypeA",
                                                           "secret-key"));
    CP3_CHECK(digest != cp3::runtime::sharedResourceDigest("pkg.b", "TypeA",
                                                           "secret-key"));
    CP3_CHECK(digest != cp3::runtime::sharedResourceDigest("pkg.a", "TypeB",
                                                           "secret-key"));
    CP3_CHECK(digest != cp3::runtime::sharedResourceDigest("pkg.a", "TypeA",
                                                           "other-key"));
    // Length framing: field boundaries cannot be shifted to collide.
    CP3_CHECK(cp3::runtime::sharedResourceDigest("ab", "c", "") !=
              cp3::runtime::sharedResourceDigest("a", "bc", ""));
    CP3_CHECK_EQ(cp3::runtime::detail::sharedResourceRegistrySize(), std::size_t{0});
}

void testConcurrentFactoryOnceAndDestroyOnOwner() {
    auto rec = std::make_shared<Recorder>();
    const std::thread::id mainId = std::this_thread::get_id();
    constexpr int kThreads = 20;

    struct Slot {
        std::optional<NativeHandle> handle;
        bool settled = false;
        bool rejected = false;
        std::string error;
        std::thread::id caller;
    };
    std::vector<Slot> slots(static_cast<std::size_t>(kThreads));
    std::vector<std::thread> threads;
    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&, i] {
            slots[static_cast<std::size_t>(i)].caller = std::this_thread::get_id();
            auto factory = [rec]() -> NativePtr {
                rec->recordFactory("concurrent");
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
                return makeNative(rec, "concurrent");
            };
            auto p = getOrCreate<NativePtr>("pkg.concurrent", "Native", "the-key",
                                             factory, makeDestroyer(rec));
            p.then([&slots, i](const NativeHandle& h) {
                slots[static_cast<std::size_t>(i)].handle = h;
                slots[static_cast<std::size_t>(i)].settled = true;
            }).catchError([&slots, i](const Thrown& reason) {
                slots[static_cast<std::size_t>(i)].rejected = true;
                slots[static_cast<std::size_t>(i)].error =
                    reason.asError()->message;
                slots[static_cast<std::size_t>(i)].settled = true;
            });
            if (!pumpUntil(
                    [&slots, i] { return slots[static_cast<std::size_t>(i)].settled; })) {
                slots[static_cast<std::size_t>(i)].error = "timeout";
                slots[static_cast<std::size_t>(i)].settled = true;
            }
        });
    }
    for (auto& t : threads) t.join();

    CP3_CHECK_EQ(rec->factoriesFor("concurrent"), 1);
    CP3_CHECK_EQ(rec->factories(), 1);
    CP3_CHECK(rec->factoryTid() != mainId);
    std::set<const void*> identities;
    Native* firstPtr = nullptr;
    int firstId = -1;
    for (int i = 0; i < kThreads; ++i) {
        Slot& slot = slots[static_cast<std::size_t>(i)];
        CP3_CHECK(!slot.rejected);
        CP3_CHECK(slot.handle.has_value());
        if (!slot.handle) continue;
        CP3_CHECK(slot.handle->valid());
        CP3_CHECK(slot.handle->ownerThreadId() == rec->factoryTid());
        CP3_CHECK(slot.handle->ownerThreadId() != slot.caller);
        identities.insert(slot.handle->identity());
        if (firstPtr == nullptr) {
            firstPtr = slot.handle->value().get();
            firstId = slot.handle->value()->id;
        } else {
            CP3_CHECK(slot.handle->value().get() == firstPtr);
            CP3_CHECK_EQ(slot.handle->value()->id, firstId);
            CP3_CHECK(!slot.handle->sharesOwnershipWith(*slots[0].handle));
        }
    }
    CP3_CHECK_EQ(identities.size(), std::size_t{kThreads});
    CP3_CHECK_EQ(cp3::runtime::detail::sharedResourceRegistrySize(), std::size_t{1});

    NativePtr keepAlive = slots[0].handle->value();
    // Release all but the last (slot 0 twice: double release is a no-op).
    slots[0].handle->release();
    slots[0].handle->release();
    CP3_CHECK(!slots[0].handle->valid());
    for (int i = 1; i + 1 < kThreads; ++i) {
        slots[static_cast<std::size_t>(i)].handle->release();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    CP3_CHECK_EQ(rec->destroys(), 0);

    slots.back().handle->release();
    slots.back().handle->release();
    CP3_CHECK(waitFor([&rec] { return rec->destroys() == 1; }));
    CP3_CHECK_EQ(rec->destroys(), 1);
    CP3_CHECK(rec->destroyTid() == rec->factoryTid());
    CP3_CHECK(rec->destroyTid() != mainId);
    CP3_CHECK(keepAlive->closed);
    CP3_CHECK(waitFor([] {
        return cp3::runtime::detail::sharedResourceRegistrySize() == 0;
    }));

    // Next acquire for the same triple re-creates (fresh factory + entry).
    auto again = acquireMain(
        "pkg.concurrent", "Native", "the-key",
        [rec]() -> NativePtr {
            rec->recordFactory("concurrent");
            return makeNative(rec, "concurrent");
        },
        makeDestroyer(rec));
    CP3_CHECK(again.fulfilled);
    CP3_CHECK_EQ(rec->factoriesFor("concurrent"), 2);
    if (again.handle) {
        CP3_CHECK(again.handle->value()->id != firstId);
        again.handle->release();
    }
    CP3_CHECK(waitFor([&rec] { return rec->destroys() == 2; }));
    keepAlive.reset();
}

void testPendingOpBlocksDestroy() {
    auto rec = std::make_shared<Recorder>();
    auto factory = [rec]() -> NativePtr {
        rec->recordFactory("ops");
        return makeNative(rec, "ops");
    };
    auto one = acquireMain("pkg.ops", "Native", "k", factory, makeDestroyer(rec));
    auto two = acquireMain("pkg.ops", "Native", "k", factory, makeDestroyer(rec));
    CP3_CHECK(one.fulfilled && two.fulfilled);
    CP3_CHECK_EQ(rec->factories(), 1);
    if (!one.handle || !two.handle) return;

    // Direct begin/end pair on a valid handle.
    CP3_CHECK(two.handle->beginOp());
    two.handle->endOp();

    one.handle->release();
    one.handle->release();  // double release: no-op
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    CP3_CHECK_EQ(rec->destroys(), 0);

    auto guard = two.handle->beginOpGuard();
    CP3_CHECK(guard.active());
    two.handle->release();
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    CP3_CHECK_EQ(rec->destroys(), 0);  // the op pin still holds the entry

    guard.end();
    guard.end();  // idempotent
    CP3_CHECK(waitFor([&rec] { return rec->destroys() == 1; }));
    CP3_CHECK_EQ(rec->destroys(), 1);
}

void testPinnedDispatchReleaseDuringArguments() {
    auto rec = std::make_shared<Recorder>();
    auto result = acquireMain("pkg.dispatch", "Native", "k",
        [rec] { return makeNative(rec, "dispatch"); }, makeDestroyer(rec));
    CP3_CHECK(result.fulfilled);
    if (!result.handle) return;

    auto alias = *result.handle;
    auto [box, guard] = result.handle->beginDispatch();
    auto* owner = guard.ownerLoop();
    CP3_CHECK(owner != nullptr);
    CP3_CHECK(*box == alias.value());
    // Argument evaluation can release the same acquisition through an alias.
    alias.release();
    CP3_CHECK_EQ(rec->destroys(), 0);
    auto& caller = cp3::runtime::currentLoop();
    const auto pending = caller.pending();
    const bool posted = result.handle->postPinnedCall(owner, caller,
        [box = std::move(box), guard = std::move(guard)] {});
    CP3_CHECK(!posted);
    CP3_CHECK_EQ(caller.pending(), pending);
    CP3_CHECK(waitFor([&rec] { return rec->destroys() == 1; }));
    bool threw = false;
    try {
        (void)result.handle->beginDispatch();
    } catch (const std::logic_error&) {
        threw = true;
    }
    CP3_CHECK(threw);
}

void testFactoryFailureRejectsAllAndRetry() {
    auto rec = std::make_shared<Recorder>();
    auto failFlag = std::make_shared<std::atomic<bool>>(true);
    auto factory = [rec, failFlag]() -> NativePtr {
        rec->recordFactory("flaky");
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
        if (failFlag->load()) {
            throw std::runtime_error("boom-first");
        }
        return makeNative(rec, "flaky");
    };

    constexpr int kWaiters = 5;
    struct Slot {
        bool settled = false;
        bool rejected = false;
        std::string error;
        std::optional<NativeHandle> handle;
    };
    std::vector<Slot> slots(static_cast<std::size_t>(kWaiters));
    std::vector<std::thread> threads;
    for (int i = 0; i < kWaiters; ++i) {
        threads.emplace_back([&, i] {
            auto p = getOrCreate<NativePtr>("pkg.flaky", "Native", "k", factory,
                                             makeDestroyer(rec));
            p.then([&slots, i](const NativeHandle& h) {
                slots[static_cast<std::size_t>(i)].handle = h;
                slots[static_cast<std::size_t>(i)].settled = true;
            }).catchError([&slots, i](const Thrown& reason) {
                slots[static_cast<std::size_t>(i)].rejected = true;
                slots[static_cast<std::size_t>(i)].error =
                    reason.asError()->message;
                slots[static_cast<std::size_t>(i)].settled = true;
            });
            pumpUntil([&slots, i] { return slots[static_cast<std::size_t>(i)].settled; });
        });
    }
    for (auto& t : threads) t.join();

    CP3_CHECK_EQ(rec->factoriesFor("flaky"), 1);
    CP3_CHECK_EQ(rec->destroys(), 0);
    for (int i = 0; i < kWaiters; ++i) {
        Slot& slot = slots[static_cast<std::size_t>(i)];
        CP3_CHECK(slot.rejected);
        CP3_CHECK(slot.error.find("boom-first") != std::string::npos);
        CP3_CHECK(!slot.handle.has_value());
    }
    CP3_CHECK(waitFor([] {
        return cp3::runtime::detail::sharedResourceRegistrySize() == 0;
    }));

    failFlag->store(false);
    auto retry = acquireMain("pkg.flaky", "Native", "k", factory, makeDestroyer(rec));
    CP3_CHECK(retry.fulfilled);
    CP3_CHECK_EQ(rec->factoriesFor("flaky"), 2);
    if (retry.handle) retry.handle->release();
    CP3_CHECK(waitFor([&rec] { return rec->destroys() == 1; }));
}

void testAsyncFactories() {
    auto rec = std::make_shared<Recorder>();
    const std::thread::id mainId = std::this_thread::get_id();

    // Async success: the factory returns a promise fulfilled by an owner-loop
    // timer, so publication happens from the owner loop.
    auto asyncOk = [rec]() -> Promise<NativePtr> {
        rec->recordFactory("async-ok");
        Promise<NativePtr> p = Promise<NativePtr>::pending();
        EventLoop& ownerLoop = cp3::runtime::currentLoop();
        ownerLoop.addTimer(10, [p, rec]() mutable {
            p.fulfill(makeNative(rec, "async-ok"));
        });
        return p;
    };
    auto ok = acquireMain("pkg.async", "Native", "ok", asyncOk, makeDestroyer(rec));
    CP3_CHECK(ok.fulfilled);
    CP3_CHECK_EQ(rec->factoriesFor("async-ok"), 1);
    CP3_CHECK(rec->factoryTid() != mainId);
    if (ok.handle) {
        CP3_CHECK(ok.handle->ownerThreadId() == rec->factoryTid());
        ok.handle->release();
    }
    CP3_CHECK(waitFor([&rec] { return rec->destroys() == 1; }));
    CP3_CHECK(rec->destroyTid() == rec->factoryTid());

    // Async failure, then a sync retry on the same triple.
    auto mode = std::make_shared<std::atomic<int>>(0);
    auto flakyAsync = [rec, mode]() -> Promise<NativePtr> {
        rec->recordFactory("async-flaky");
        Promise<NativePtr> p = Promise<NativePtr>::pending();
        if (mode->load() == 0) {
            cp3::runtime::currentLoop().addTimer(5, [p]() mutable {
                try {
                    throw std::runtime_error("async-boom");
                } catch (...) {
                    p.rejectWith(Thrown::fromCurrentException());
                }
            });
            return p;
        }
        p.fulfill(makeNative(rec, "async-flaky"));
        return p;
    };
    auto bad = acquireMain("pkg.async", "Native", "flaky", flakyAsync,
                           makeDestroyer(rec));
    CP3_CHECK(bad.rejected);
    CP3_CHECK(bad.error.find("async-boom") != std::string::npos);
    CP3_CHECK_EQ(rec->destroys(), 1);  // unchanged: nothing was created

    mode->store(1);
    auto good = acquireMain("pkg.async", "Native", "flaky", flakyAsync,
                            makeDestroyer(rec));
    CP3_CHECK(good.fulfilled);
    CP3_CHECK_EQ(rec->factoriesFor("async-flaky"), 2);
    if (good.handle) good.handle->release();
    CP3_CHECK(waitFor([&rec] { return rec->destroys() == 2; }));
}

void testDistinctTriples() {
    auto rec = std::make_shared<Recorder>();
    auto mkFactory = [rec](const std::string& tag) {
        return [rec, tag]() -> NativePtr {
            rec->recordFactory(tag);
            return makeNative(rec, tag);
        };
    };
    auto a = acquireMain("pkg.one", "Native", "same-key", mkFactory("a"),
                         makeDestroyer(rec));
    auto b = acquireMain("pkg.two", "Native", "same-key", mkFactory("b"),
                         makeDestroyer(rec));
    auto c = acquireMain("pkg.one", "OtherNative", "same-key", mkFactory("c"),
                         makeDestroyer(rec));
    auto d = acquireMain("pkg.one", "Native", "other-key", mkFactory("d"),
                         makeDestroyer(rec));
    CP3_CHECK(a.fulfilled && b.fulfilled && c.fulfilled && d.fulfilled);
    CP3_CHECK_EQ(rec->factories(), 4);
    if (a.handle && b.handle && c.handle && d.handle) {
        std::set<int> ids{a.handle->value()->id, b.handle->value()->id,
                          c.handle->value()->id, d.handle->value()->id};
        CP3_CHECK_EQ(ids.size(), std::size_t{4});
        CP3_CHECK(a.handle->digest() != b.handle->digest());
        CP3_CHECK(a.handle->digest() != c.handle->digest());
        CP3_CHECK(a.handle->digest() != d.handle->digest());
        CP3_CHECK_EQ(cp3::runtime::detail::sharedResourceRegistrySize(),
                     std::size_t{4});
        a.handle->release();
        b.handle->release();
        c.handle->release();
        d.handle->release();
    }
    CP3_CHECK(waitFor([&rec] { return rec->destroys() == 4; }));
    CP3_CHECK(waitFor([] {
        return cp3::runtime::detail::sharedResourceRegistrySize() == 0;
    }));
}

void testReentrantFactories() {
    const std::thread::id mainId = std::this_thread::get_id();

    // Different key from inside a sync factory: must not deadlock; the inner
    // promise settles onto the outer entry's owner loop.
    {
        auto rec = std::make_shared<Recorder>();
        struct OtherState {
            std::mutex mu;
            std::optional<NativeHandle> handle;
            bool settled = false;
            std::string error;
        };
        auto otherState = std::make_shared<OtherState>();
        auto factoryB = [rec]() -> NativePtr {
            rec->recordFactory("other");
            return makeNative(rec, "other");
        };
        auto destroyerB = makeDestroyer(rec);
        auto factoryA = [rec, factoryB, destroyerB, otherState]() -> NativePtr {
            rec->recordFactory("outer");
            auto p = getOrCreate<NativePtr>("pkg.reenter", "OtherNative", "other-key",
                                             factoryB, destroyerB);
            p.then([otherState](const NativeHandle& h) {
                std::lock_guard<std::mutex> lock(otherState->mu);
                otherState->handle = h;
                otherState->settled = true;
            }).catchError([otherState](const Thrown& reason) {
                std::lock_guard<std::mutex> lock(otherState->mu);
                otherState->error = reason.asError()->message;
                otherState->settled = true;
            });
            return makeNative(rec, "outer");
        };
        auto outer = acquireMain("pkg.reenter", "Native", "outer-key", factoryA,
                                 makeDestroyer(rec));
        CP3_CHECK(outer.fulfilled);
        CP3_CHECK(waitFor([otherState] {
            std::lock_guard<std::mutex> lock(otherState->mu);
            return otherState->settled;
        }));
        {
            std::lock_guard<std::mutex> lock(otherState->mu);
            CP3_CHECK(otherState->error.empty());
            CP3_CHECK(otherState->handle.has_value());
            if (otherState->handle && outer.handle) {
                CP3_CHECK(otherState->handle->value()->tag == "other");
                CP3_CHECK(outer.handle->value()->tag == "outer");
                CP3_CHECK(otherState->handle->ownerThreadId() !=
                          outer.handle->ownerThreadId());
                otherState->handle->release();
            }
        }
        if (outer.handle) outer.handle->release();
        CP3_CHECK(waitFor([&rec] { return rec->destroys() == 2; }));
        CP3_CHECK(rec->factoryTid() != mainId);
    }

    // Same key from inside its own factory: rejected, never a deadlock, and
    // the outer creation still succeeds with exactly one factory run.
    {
        auto rec = std::make_shared<Recorder>();
        struct SelfState {
            std::mutex mu;
            bool rejected = false;
            bool fulfilled = false;
            std::string error;
        };
        auto selfState = std::make_shared<SelfState>();
        auto innerFactory = [rec]() -> NativePtr {
            rec->recordFactory("self-inner");
            return makeNative(rec, "self-inner");
        };
        auto innerDestroyer = makeDestroyer(rec);
        auto factory = [rec, innerFactory, innerDestroyer, selfState]() -> NativePtr {
            rec->recordFactory("self");
            auto p = getOrCreate<NativePtr>("pkg.self", "Native", "self-key",
                                             innerFactory, innerDestroyer);
            p.then([selfState](const NativeHandle&) {
                std::lock_guard<std::mutex> lock(selfState->mu);
                selfState->fulfilled = true;
            }).catchError([selfState](const Thrown& reason) {
                std::lock_guard<std::mutex> lock(selfState->mu);
                selfState->rejected = true;
                selfState->error = reason.asError()->message;
            });
            return makeNative(rec, "self");
        };
        auto outer = acquireMain("pkg.self", "Native", "self-key", factory,
                                 makeDestroyer(rec));
        CP3_CHECK(outer.fulfilled);
        CP3_CHECK(waitFor([selfState] {
            std::lock_guard<std::mutex> lock(selfState->mu);
            return selfState->rejected || selfState->fulfilled;
        }));
        {
            std::lock_guard<std::mutex> lock(selfState->mu);
            CP3_CHECK(selfState->rejected);
            CP3_CHECK(!selfState->fulfilled);
            CP3_CHECK(selfState->error.find("re-entrant") != std::string::npos);
        }
        CP3_CHECK_EQ(rec->factoriesFor("self"), 1);
        CP3_CHECK_EQ(rec->factoriesFor("self-inner"), 0);
        if (outer.handle) outer.handle->release();
        CP3_CHECK(waitFor([&rec] { return rec->destroys() == 1; }));
    }
}

void testTypeMismatchRejected() {
    auto rec = std::make_shared<Recorder>();
    auto factory = [rec]() -> NativePtr {
        rec->recordFactory("typed");
        return makeNative(rec, "typed");
    };
    auto good = acquireMain("pkg.typed", "Native", "k", factory, makeDestroyer(rec));
    CP3_CHECK(good.fulfilled);

    bool rejected = false;
    std::string error;
    auto wrong = getOrCreate<int>("pkg.typed", "Native", "k", []() -> int { return 7; });
    wrong.then([](const SharedResourceHandle<int>&) {})
        .catchError([&](const Thrown& reason) {
        rejected = true;
        error = reason.asError()->message;
    });
    CP3_CHECK(pumpUntil([&] { return rejected; }));
    CP3_CHECK(error.find("type mismatch") != std::string::npos);
    CP3_CHECK_EQ(rec->factories(), 1);
    if (good.handle) {
        CP3_CHECK(good.handle->valid());
        good.handle->release();
    }
    CP3_CHECK(waitFor([&rec] { return rec->destroys() == 1; }));
}

void testAsyncCleanup() {
    auto rec = std::make_shared<Recorder>();
    auto out = acquireMain("pkg.cleanup", "Native", "k", [rec] {
        rec->recordFactory("cleanup");
        return makeNative(rec, "cleanup");
    }, [rec](const NativePtr&) {
        auto completion = Promise<void>::pending();
        cp3::runtime::currentLoop().addTimer(5, [rec, completion]() mutable {
            rec->recordDestroy();
            completion.fulfill();
        });
        return completion;
    });
    CP3_CHECK(out.fulfilled);
    if (!out.handle) return;
    out.handle->release();
    out.handle->release();
    CP3_CHECK(waitFor([&rec] { return rec->nativeDtors() == 1; }));
    CP3_CHECK_EQ(rec->destroys(), 1);
    CP3_CHECK(rec->nativeDtorTid() == rec->factoryTid());
}

void testDefaultDestroyerRunsValueDtorOnOwner() {
    auto rec = std::make_shared<Recorder>();
    const std::thread::id mainId = std::this_thread::get_id();
    auto out = acquireMainDefault(
        "pkg.defaultdestroy", "Native", "k", [rec]() -> NativePtr {
            rec->recordFactory("defaultdestroy");
            return makeNative(rec, "defaultdestroy");
        });
    CP3_CHECK(out.fulfilled);
    if (!out.handle) return;
    CP3_CHECK_EQ(rec->nativeDtors(), 0);
    out.handle->release();
    CP3_CHECK(waitFor([&rec] { return rec->nativeDtors() == 1; }));
    CP3_CHECK(rec->nativeDtorTid() == rec->factoryTid());
    CP3_CHECK(rec->nativeDtorTid() != mainId);
    CP3_CHECK_EQ(rec->destroys(), 0);  // default destroyer records nothing
}

}  // namespace

int main() {
    testAsyncCleanup();
    testDigestAndSha256();
    std::fprintf(stderr, "[shared_resource_test] digest ok\n");
    testConcurrentFactoryOnceAndDestroyOnOwner();
    std::fprintf(stderr, "[shared_resource_test] concurrent-once + destroy-on-owner ok\n");
    testPendingOpBlocksDestroy();
    testPinnedDispatchReleaseDuringArguments();
    std::fprintf(stderr, "[shared_resource_test] pending-op ok\n");
    testFactoryFailureRejectsAllAndRetry();
    std::fprintf(stderr, "[shared_resource_test] failure-retry ok\n");
    testAsyncFactories();
    std::fprintf(stderr, "[shared_resource_test] async factories ok\n");
    testDistinctTriples();
    std::fprintf(stderr, "[shared_resource_test] distinct triples ok\n");
    testReentrantFactories();
    std::fprintf(stderr, "[shared_resource_test] re-entrancy ok\n");
    testTypeMismatchRejected();
    std::fprintf(stderr, "[shared_resource_test] type mismatch ok\n");
    testDefaultDestroyerRunsValueDtorOnOwner();
    std::fprintf(stderr, "[shared_resource_test] default destroyer ok\n");
    return cp3test::summary("shared_resource_test");
}
