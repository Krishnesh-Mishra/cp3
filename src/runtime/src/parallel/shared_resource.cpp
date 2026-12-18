// =============================================================================
// cp3/src/parallel/shared_resource.cpp - SharedResourcePhase 0 core: digest
// registry, per-entry owner threads, factory publish/failure fan-out, and
// reference/op-count driven destroy. The contract is in
// cp3/parallel/shared_resource.hpp; this file is its non-template core.
//
// SHA-256 below is a compact, self-contained FIPS 180-4 implementation (the
// standard constants and round function). It exists so the core runtime does
// not pull std/crypto's libsodium archive into every program that touches a
// shared resource; the framing in sharedResourceDigest feeds fields directly
// from the caller's string_views, so no plaintext key copy is ever retained
// by this translation unit either.
// =============================================================================
#include "cp3/parallel/shared_resource.hpp"

#include <algorithm>
#include <cstring>

namespace cp3::runtime {
namespace detail {
namespace {

// --- SHA-256 -----------------------------------------------------------------
class Sha256 {
public:
    Sha256() = default;

    void update(const void* data, std::size_t len) {
        totalLen_ += len;
        feed(static_cast<const std::uint8_t*>(data), len);
    }

    std::array<std::uint8_t, 32> finish() {
        const std::uint64_t bitLen = totalLen_ * 8;
        const std::uint8_t pad = 0x80;
        feed(&pad, 1);
        const std::uint8_t zero = 0;
        while (blockLen_ != 56) {
            feed(&zero, 1);
        }
        std::uint8_t lenBuf[8];
        for (int i = 0; i < 8; ++i) {
            lenBuf[i] = static_cast<std::uint8_t>(bitLen >> (56 - 8 * i));
        }
        feed(lenBuf, 8);
        std::array<std::uint8_t, 32> out{};
        for (int i = 0; i < 8; ++i) {
            out[4 * i] = static_cast<std::uint8_t>(state_[i] >> 24);
            out[4 * i + 1] = static_cast<std::uint8_t>(state_[i] >> 16);
            out[4 * i + 2] = static_cast<std::uint8_t>(state_[i] >> 8);
            out[4 * i + 3] = static_cast<std::uint8_t>(state_[i]);
        }
        return out;
    }

private:
    static std::uint32_t rotr(std::uint32_t x, unsigned n) noexcept {
        return (x >> n) | (x << (32 - n));
    }

    void feed(const std::uint8_t* p, std::size_t len) {
        while (len > 0) {
            const std::size_t take = std::min(len, block_.size() - blockLen_);
            std::memcpy(block_.data() + blockLen_, p, take);
            blockLen_ += take;
            p += take;
            len -= take;
            if (blockLen_ == block_.size()) {
                process(block_.data());
                blockLen_ = 0;
            }
        }
    }

    void process(const std::uint8_t* p) {
        static constexpr std::uint32_t K[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu,
            0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u,
            0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u,
            0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
            0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u,
            0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
            0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
            0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u,
            0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u, 0x1e376c08u,
            0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu,
            0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
            0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(p[4 * i]) << 24) |
                   (static_cast<std::uint32_t>(p[4 * i + 1]) << 16) |
                   (static_cast<std::uint32_t>(p[4 * i + 2]) << 8) |
                   static_cast<std::uint32_t>(p[4 * i + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^
                                     (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^
                                     (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
        std::uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ (~e & g);
            const std::uint32_t t1 = h + s1 + ch + K[i] + w[i];
            const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t t2 = s0 + maj;
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        state_[0] += a;
        state_[1] += b;
        state_[2] += c;
        state_[3] += d;
        state_[4] += e;
        state_[5] += f;
        state_[6] += g;
        state_[7] += h;
    }

    std::uint32_t state_[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                               0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    std::array<std::uint8_t, 64> block_{};
    std::size_t blockLen_ = 0;
    std::uint64_t totalLen_ = 0;
};

// --- registry ------------------------------------------------------------------
// Leaked process-global singleton (like the per-thread loops): owner threads
// are detached and may outlive any static teardown, so the registry - and
// dropping the last entry from an exiting owner thread - must stay safe at
// process exit.
struct Registry {
    std::mutex mu;
    std::unordered_map<SharedResourceDigest, std::shared_ptr<SharedResourceEntry>,
                       SharedResourceDigestHash>
        map;
};

Registry& registrySingleton() {
    static Registry* registry = new Registry();
    return *registry;
}

void evictIfCurrent(const std::shared_ptr<SharedResourceEntry>& entry) noexcept {
    try {
        Registry& reg = registrySingleton();
        std::lock_guard<std::mutex> lock(reg.mu);
        auto it = reg.map.find(entry->digest());
        if (it != reg.map.end() && it->second == entry) {
            reg.map.erase(it);
        }
    } catch (...) {
    }
}

Thrown makeReason(std::string message) {
    return Thrown::makeError(makeRef<::cp3::Error>(std::move(message)));
}

void scheduleOwnerShutdown(const std::shared_ptr<SharedResourceEntry>& entry) noexcept {
    const bool posted = postToSharedResourceOwner(
        entry, Task{[entry]() { entry->shutdownOwnerLoop(); }});
    if (!posted && std::this_thread::get_id() == entry->ownerThreadId()) {
        entry->shutdownOwnerLoop();
    }
}

void scheduleDestroy(const std::shared_ptr<SharedResourceEntry>& entry) noexcept {
    // Evict first: the next claim for this digest creates a fresh entry on a
    // fresh owner thread even while this destroy task is still queued.
    evictIfCurrent(entry);
    const bool posted = postToSharedResourceOwner(
        entry, Task{[entry]() { entry->runDestroyOnOwner(); }});
    if (!posted && std::this_thread::get_id() == entry->ownerThreadId()) {
        entry->runDestroyOnOwner();
    }
}

}  // namespace

std::array<std::uint8_t, 32> sharedResourceSha256(std::string_view data) {
    Sha256 h;
    h.update(data.data(), data.size());
    return h.finish();
}

// -----------------------------------------------------------------------------
// Entry
// -----------------------------------------------------------------------------
SharedResourceEntry::SharedResourceEntry(SharedResourceDigest digest,
                                         std::type_index type)
    : digest_(digest), type_(type) {}

SharedResourceEntry::~SharedResourceEntry() = default;

bool SharedResourceEntry::tryMarkDestroyingLocked() noexcept {
    if (state_.load(std::memory_order_acquire) == State::Ready && refs_ == 0 &&
        ops_ == 0 && !destroyScheduled_) {
        destroyScheduled_ = true;
        state_.store(State::Destroying, std::memory_order_release);
        return true;
    }
    return false;
}

void SharedResourceEntry::waitForOwnerStarted() {
    std::unique_lock<std::mutex> lock(mu_);
    ownerStartedCv_.wait(lock, [this] { return ownerStarted_; });
}

void SharedResourceEntry::runOwnerLoop() {
    EventLoop& loop = currentLoop();  // leaked per-thread loop (eventloop.cpp)
    {
        std::lock_guard<std::mutex> lock(mu_);
        ownerLoop_.store(&loop, std::memory_order_release);
        ownerThreadId_ = std::this_thread::get_id();
        ownerStarted_ = true;
    }
    ownerStartedCv_.notify_all();
    // Self-retain: run() must stay alive (blocked) while idle awaiting the
    // factory task / async-factory continuations / the destroy task. The
    // matching release is in shutdownOwnerLoop(), exactly once.
    loop.retainExternal();
    loop.run();
    // Thread exits here; the loop stays leaked. The entry (whose thread
    // object was detached at spawn) may be freed by whatever drops its last
    // reference - possibly this thread's own captures - so nothing here may
    // touch entry members after run() returns except those captures' own
    // destruction, which is plain field destruction.
}

void SharedResourceEntry::shutdownOwnerLoop() noexcept {
    EventLoop* loop = nullptr;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (ownerShutdownDone_) {
            return;
        }
        ownerShutdownDone_ = true;
        loop = ownerLoop_.load(std::memory_order_acquire);
    }
    if (loop != nullptr) {
        loop->releaseExternal();
        loop->stop();
    }
}

void SharedResourceEntry::runDestroyOnOwner() noexcept {
    OwnerCleanup destroyer;
    std::shared_ptr<void> erased;
    {
        std::lock_guard<std::mutex> lock(mu_);
        destroyer = std::move(destroyer_);
        erased = std::move(erasedValue_);
    }
    // Keep the owner loop and the resource alive through asynchronous teardown.
    auto finish = [self = shared_from_this(), erased = std::move(erased)]() mutable {
        erased.reset();
        self->state_.store(State::Destroyed, std::memory_order_release);
        self->shutdownOwnerLoop();
    };
    if (destroyer) {
        try {
            destroyer(finish);
            return;
        } catch (...) {
            // Cleanup failure cannot strand the owner thread.
        }
    }
    finish();
}

// -----------------------------------------------------------------------------
// Claim / publish / lifetime core
// -----------------------------------------------------------------------------
SharedResourceClaim claimSharedResource(const SharedResourceDigest& digest,
                                       std::type_index type, EventLoop* /*callerLoop*/,
                                       SharedResourceEntry::Waiter waiter) {
    SharedResourceClaim claim;
    const std::thread::id callerThread = std::this_thread::get_id();
    Registry& reg = registrySingleton();
    std::lock_guard<std::mutex> regLock(reg.mu);

    auto it = reg.map.find(digest);
    if (it == reg.map.end()) {
        auto entry = std::make_shared<SharedResourceEntry>(digest, type);
        {
            std::lock_guard<std::mutex> lock(entry->mu_);
            entry->refs_ = 1;
            entry->waiters_.push_back(std::move(waiter));
        }
        reg.map.emplace(digest, entry);
        claim.outcome = SharedResourceClaim::Outcome::Creator;
        claim.entry = std::move(entry);
        return claim;
    }

    auto entry = it->second;
    claim.entry = entry;
    std::lock_guard<std::mutex> lock(entry->mu_);

    if (entry->type_ != type) {
        claim.outcome = SharedResourceClaim::Outcome::Rejected;
        claim.rejectReason = makeReason(
            "cp3 shared_resource: type mismatch for shared resource identity");
        return claim;
    }

    const auto state = entry->state_.load(std::memory_order_acquire);
    if (state == SharedResourceEntry::State::Destroying ||
        state == SharedResourceEntry::State::Destroyed ||
        state == SharedResourceEntry::State::Failed) {
        // Stale entry still mapped (its eviction is in flight on its owner);
        // replace it with a fresh Creating entry. Evict-if-current on the
        // old entry will not remove this replacement (pointer compare).
        auto fresh = std::make_shared<SharedResourceEntry>(digest, type);
        {
            std::lock_guard<std::mutex> freshLock(fresh->mu_);
            fresh->refs_ = 1;
            fresh->waiters_.push_back(std::move(waiter));
        }
        it->second = fresh;
        claim.entry = fresh;
        claim.outcome = SharedResourceClaim::Outcome::Creator;
        return claim;
    }

    if (state == SharedResourceEntry::State::Creating && entry->ownerStarted_ &&
        entry->ownerThreadId_ == callerThread) {
        // Same-key re-entrancy from the entry's own factory/owner thread:
        // joining would wait for a factory that is waiting for this call.
        claim.outcome = SharedResourceClaim::Outcome::Rejected;
        claim.rejectReason = makeReason(
            "cp3 shared_resource: re-entrant acquire of the same shared "
            "resource from its own factory");
        return claim;
    }

    ++entry->refs_;
    if (state == SharedResourceEntry::State::Ready) {
        claim.outcome = SharedResourceClaim::Outcome::JoinedReady;
        claim.readyValue = entry->erasedValue_;
    } else {
        entry->waiters_.push_back(std::move(waiter));
        claim.outcome = SharedResourceClaim::Outcome::JoinedCreating;
    }
    return claim;
}

void postSharedResourceSettlement(EventLoop* loop, SharedResourceEntry::SettleFn settle,
                                  bool ok, std::shared_ptr<void> valueBox,
                                  Thrown reason) noexcept {
    if (loop == nullptr) {
        return;
    }
    if (!settle) {
        loop->releaseExternal();
        return;
    }
    try {
        loop->postFromThread(Task{[loop, settle = std::move(settle), ok,
                                   valueBox = std::move(valueBox),
                                   reason = std::move(reason)]() mutable {
            // Runs on `loop`'s thread: promise settlement is loop-confined,
            // so this is the only place the promise is touched. `loop` is a
            // leaked per-thread loop, so posting/running/dropping this task
            // is memory-safe even if that thread has exited (the task then
            // simply never runs - see the header's loop-death section).
            try {
                settle(ok, valueBox, reason);
            } catch (...) {
            }
            loop->releaseExternal();
        }});
    } catch (...) {
        loop->releaseExternal();
    }
}

void publishSharedResourceSuccess(const std::shared_ptr<SharedResourceEntry>& entry,
                                  std::shared_ptr<void> erasedValue,
                                  OwnerCleanup destroyer) noexcept {
    try {
        std::vector<SharedResourceEntry::Waiter> waiters;
        std::shared_ptr<void> snapshot;
        {
            std::lock_guard<std::mutex> lock(entry->mu_);
            if (entry->state_.load(std::memory_order_acquire) !=
                SharedResourceEntry::State::Creating) {
                return;
            }
            entry->erasedValue_ = std::move(erasedValue);
            entry->destroyer_ = std::move(destroyer);
            entry->state_.store(SharedResourceEntry::State::Ready,
                                std::memory_order_release);
            waiters = std::move(entry->waiters_);
            snapshot = entry->erasedValue_;
        }
        for (auto& waiter : waiters) {
            postSharedResourceSettlement(waiter.loop, waiter.settle, true, snapshot,
                                         Thrown{});
        }
    } catch (...) {
    }
}

void publishSharedResourceFailure(const std::shared_ptr<SharedResourceEntry>& entry,
                                  Thrown reason) noexcept {
    try {
        std::vector<SharedResourceEntry::Waiter> waiters;
        {
            std::lock_guard<std::mutex> lock(entry->mu_);
            if (entry->state_.load(std::memory_order_acquire) !=
                SharedResourceEntry::State::Creating) {
                return;
            }
            entry->state_.store(SharedResourceEntry::State::Failed,
                                std::memory_order_release);
            waiters = std::move(entry->waiters_);
            // Roll back the pending acquisitions; no handles are delivered.
            entry->refs_ = entry->refs_ >= waiters.size()
                               ? entry->refs_ - waiters.size()
                               : 0;
        }
        evictIfCurrent(entry);
        for (auto& waiter : waiters) {
            postSharedResourceSettlement(waiter.loop, waiter.settle, false, nullptr,
                                         reason);
        }
        scheduleOwnerShutdown(entry);
    } catch (...) {
    }
}

void spawnSharedResourceOwner(const std::shared_ptr<SharedResourceEntry>& entry) {
    std::thread thread([entry]() { entry->runOwnerLoop(); });
    thread.detach();  // entry lifetime never joins the owner (see header)
    entry->waitForOwnerStarted();
}

bool postToSharedResourceOwner(const std::shared_ptr<SharedResourceEntry>& entry,
                               Task task) noexcept {
    EventLoop* loop = entry ? entry->ownerLoop() : nullptr;
    if (loop == nullptr) {
        return false;
    }
    try {
        loop->postFromThread(std::move(task));
        return true;
    } catch (...) {
        return false;
    }
}

void releaseSharedResourceHandle(
    const std::shared_ptr<SharedResourceEntry>& entry) noexcept {
    bool destroy = false;
    {
        std::lock_guard<std::mutex> lock(entry->mu_);
        if (entry->refs_ > 0) {
            --entry->refs_;
        }
        destroy = entry->tryMarkDestroyingLocked();
    }
    if (destroy) {
        scheduleDestroy(entry);
    }
}

bool beginSharedResourceOp(const std::shared_ptr<SharedResourceEntry>& entry) noexcept {
    std::lock_guard<std::mutex> lock(entry->mu_);
    if (entry->state_.load(std::memory_order_acquire) !=
        SharedResourceEntry::State::Ready) {
        return false;
    }
    ++entry->ops_;
    return true;
}

void endSharedResourceOp(const std::shared_ptr<SharedResourceEntry>& entry) noexcept {
    bool destroy = false;
    {
        std::lock_guard<std::mutex> lock(entry->mu_);
        if (entry->ops_ > 0) {
            --entry->ops_;
        }
        destroy = entry->tryMarkDestroyingLocked();
    }
    if (destroy) {
        scheduleDestroy(entry);
    }
}

std::size_t sharedResourceRegistrySize() noexcept {
    Registry& reg = registrySingleton();
    std::lock_guard<std::mutex> lock(reg.mu);
    return reg.map.size();
}

SharedResourceDigest sharedResourceDigestFromParts(std::string_view packageId,
                                                   std::string_view typeId,
                                                   std::string_view key) {
    Sha256 h;
    const std::string_view domain = "cp3/shared-resource/v1";
    h.update(domain.data(), domain.size());
    const std::uint8_t separator = 0;
    h.update(&separator, 1);
    const auto feedField = [&h](std::string_view field) {
        const std::uint64_t len = field.size();
        std::uint8_t le[8];
        for (int i = 0; i < 8; ++i) {
            le[i] = static_cast<std::uint8_t>(len >> (8 * i));
        }
        h.update(le, 8);
        h.update(field.data(), field.size());
    };
    feedField(packageId);
    feedField(typeId);
    feedField(key);
    SharedResourceDigest digest;
    digest.bytes = h.finish();
    return digest;
}

}  // namespace detail

SharedResourceDigest sharedResourceDigest(std::string_view packageId,
                                          std::string_view typeId,
                                          std::string_view key) {
    return detail::sharedResourceDigestFromParts(packageId, typeId, key);
}

}  // namespace cp3::runtime
