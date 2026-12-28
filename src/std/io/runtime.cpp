// =============================================================================
// cp3/src/std/io/runtime.cpp - `std/io` reactor primitives.
//
// OWNERSHIP: the std/io family (src/std/io/**). Selected only when a program
// imports "std/io" (src/std/io/native.hpp).
//
// One fd state per descriptor, on the shared per-thread libuv loop
// (cp3/async/uv_loop.hpp). Several waiters may share one descriptor: a single
// uv_poll handle subscribes to the union of their directions and settles each
// waiter when its direction is ready. Every waiter retains the runtime loop,
// so the program does not exit while a wait is pending. Handles are
// closed (never pooled for reuse) once their waiters settle: a pooled
// handle stays bound to its original socket, and fd numbers recycled by
// unrelated sockets after close would silently subscribe the wrong one.
//
// All op settles funnel through claim-once helpers on the loop thread.
// Cross-thread events (token aborts from native threads, blocking-pool
// completions posted by the header templates) enter the loop through
// `detail::postToMainLoop` (one uv_async + mutex queue on the main loop).
//
// Threading assumption: ops are created on the CP3 main thread, which owns
// the poster target loop. A token handler registered from a non-main loop
// thread would be posted to the main loop; handlers always registering on
// the main loop thread is the supported usage.
// =============================================================================
#include "cp3/std/io.hpp"

#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <winsock2.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

#include <uv.h>

#include "cp3/async/uv_loop.hpp"

namespace cp3::runtime::io {

// =============================================================================
// CancelToken::Impl (complete here; the header only forward-declares it)
// =============================================================================
struct CancelToken::Impl {
    struct HandlerEntry {
        std::function<void()> fn;
        std::thread::id thread;
    };
    std::atomic<CancelKind> kind{CancelKind::None};
    mutable std::mutex mutex;
    std::string reason;  // under mutex; written before kind flips (abort)
    HandlerEntry handler;  // public single slot (setHandler/clearHandler)
    // Internal multi-subscriber list used by the C++ ops below, so several
    // concurrent ops may share one user token (each gets its own entry and
    // unsubscribes by id at settle). The public slot stays single-handler
    // per the header contract.
    std::vector<std::pair<std::uint64_t, HandlerEntry>> subscribers;
    std::uint64_t nextSubId = 1;
    // armDeadline state; touched on the arming (loop) thread only for the
    // timer id/flags, snapshots under mutex for cross-thread requests.
    EventLoop::TimerId deadlineTimerId = 0;
    bool deadlineArmed = false;
    std::thread::id deadlineThread;
};

// =============================================================================
// detail: main-loop poster, message helpers, blocking pool
// =============================================================================
namespace detail {
namespace {

struct MainLoopTarget {
    mutable std::mutex mutex;
    std::queue<std::function<void()>> pending;  // before ready
    std::queue<std::function<void()>> queue;
    uv_loop_t* loop = nullptr;
    uv_async_t* async = nullptr;
    std::thread::id thread;
    std::atomic<bool> ready{false};
};

// Leaked on purpose: the poster target (and its uv_async) must outlive any
// thread teardown ordering, exactly like the per-thread loop itself.
MainLoopTarget& mainTarget() {
    static MainLoopTarget* target = new MainLoopTarget();
    return *target;
}

void onMainAsync(uv_async_t*) {
    MainLoopTarget& target = mainTarget();
    for (;;) {
        std::queue<std::function<void()>> batch;
        {
            std::lock_guard<std::mutex> lock(target.mutex);
            if (target.queue.empty()) return;
            batch.swap(target.queue);
        }
        while (!batch.empty()) {
            std::function<void()> fn = std::move(batch.front());
            batch.pop();
            invokeQuietly(fn);
        }
    }
}

// Ephemeral lane for runBlocking(workers <= 0): at most ONE job executes at
// a time, excess calls queue FIFO - never unbounded threads. A single drain
// thread exists while the lane is busy; it pops entries FIFO (cancelled
// entries are skipped lazily inside each job's execution-begin claim) and,
// the moment the queue drains empty, clears `busy` under the mutex and
// exits. The next submit then spawns a fresh thread. No busy-waiting: the
// drain thread blocks only on the spawn/submit handoff under the mutex.
// Leaked like the poster target.
struct EphemeralLane {
    std::mutex mutex;
    std::queue<std::function<void()>> jobs;
    bool busy = false;

    void submit(std::function<void()> job) {
        bool spawn = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            jobs.push(std::move(job));
            if (!busy) {
                busy = true;
                spawn = true;
            }
        }
        if (spawn) std::thread([this] { drain(); }).detach();
    }

    void drain() {
        for (;;) {
            std::function<void()> job;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (jobs.empty()) {
                    busy = false;
                    return;
                }
                job = std::move(jobs.front());
                jobs.pop();
            }
            try {
                job();
            } catch (...) {
                // Jobs capture work exceptions themselves; never let a
                // lane thread die with an exception escaping.
            }
        }
    }
};

EphemeralLane& ephemeralLane() {
    static EphemeralLane* lane = new EphemeralLane();
    return *lane;
}

}  // namespace

void ensureMainLoopPoster() {
    void* handle = uv::loopHandle();
    if (handle == nullptr) return;
    MainLoopTarget& target = mainTarget();
    // The process-wide poster is published once. Failed initialization
    // leaves it unpublished so a later call can retry.
    if (target.ready.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> lock(target.mutex);
    if (target.ready.load(std::memory_order_relaxed)) return;
    auto* async = new uv_async_t();
    if (uv_async_init(static_cast<uv_loop_t*>(handle), async, &onMainAsync) != 0) {
        delete async;
        return;
    }
    async->data = nullptr;
    target.async = async;
    target.loop = static_cast<uv_loop_t*>(handle);
    target.thread = std::this_thread::get_id();
    while (!target.pending.empty()) {
        target.queue.push(std::move(target.pending.front()));
        target.pending.pop();
    }
    if (!target.queue.empty()) uv_async_send(async);
    target.ready.store(true, std::memory_order_release);
}

void postToMainLoop(std::function<void()> fn) {
    MainLoopTarget& target = mainTarget();
    uv_async_t* async = nullptr;
    {
        std::lock_guard<std::mutex> lock(target.mutex);
        if (!target.ready.load(std::memory_order_relaxed)) {
            // No loop-thread entry point has captured the main loop yet;
            // queue as pending (flushed by ensureMainLoopPoster) rather
            // than capturing whichever foreign thread calls first.
            target.pending.push(std::move(fn));
            return;
        }
        target.queue.push(std::move(fn));
        async = target.async;
    }
    uv_async_send(async);
}

std::string thrownMessage(const Thrown& thrown) {
    if (const std::string* s = thrown.get<std::string>()) return *s;
    if (const Ref<::cp3::Error>* e = thrown.get<Ref<::cp3::Error>>()) {
        if (*e) return (*e)->message;
    }
    std::string rendered = thrown.toString();
    if (rendered == "undefined" || rendered == "null" || rendered == "<value>") {
        return std::string();
    }
    return rendered;
}

std::string formatCode(double value) {
    if (std::isfinite(value) && std::trunc(value) == value &&
        std::fabs(value) <= 9007199254740991.0) {
        return std::to_string(static_cast<long long>(value));
    }
    return ::cp3::runtime::toString(value);
}

std::string cancelMessage(CancelKind kind, const std::string& reason, double timeoutMs) {
    if (kind == CancelKind::Timeout) {
        // Op-scoped deadlines know their ms; a user token armed via
        // armDeadline does not report it back, so don't invent "0 ms".
        if (timeoutMs > 0) {
            return "std/io: timed out after " + formatCode(timeoutMs) + " ms";
        }
        return "std/io: timed out";
    }
    return "AbortError: " + std::string(reason.empty() ? "aborted" : reason);
}

// Persistent pool for runBlocking(workers > 0). Leaked intentionally: its
// threads are never joined (joining at static/thread teardown would race
// process exit); detached-pool threads simply die with the process.
struct BlockingPool {
    std::mutex mutex;
    std::condition_variable cv;
    std::queue<std::function<void()>> jobs;
    std::vector<std::thread> threads;
    int desired = 0;
    int retireCount = 0;

    void ensureSize(int n) {
        std::lock_guard<std::mutex> lock(mutex);
        if (n > desired) {
            const int add = n - desired;
            desired = n;
            for (int i = 0; i < add; ++i) {
                threads.emplace_back([this] { workerLoop(); });
            }
        } else if (n < desired) {
            retireCount += desired - n;
            desired = n;
            cv.notify_all();
        }
    }

    void submit(std::function<void()> job) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            jobs.push(std::move(job));
        }
        cv.notify_one();
    }

    void workerLoop() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock, [this] { return !jobs.empty() || retireCount > 0; });
                if (jobs.empty()) {
                    if (retireCount > 0) {
                        --retireCount;
                        return;
                    }
                    continue;
                }
                job = std::move(jobs.front());
                jobs.pop();
            }
            try {
                job();
            } catch (...) {
                // Jobs capture work exceptions themselves; keep pool
                // threads alive regardless.
            }
        }
    }
};

BlockingPool& blockingPool() {
    static BlockingPool* pool = new BlockingPool();
    return *pool;
}

void blockingEnsureSize(int n) {
    if (n > 0) blockingPool().ensureSize(n);
}

void blockingSubmit(std::function<void()> job) {
    blockingPool().submit(std::move(job));
}

void blockingSubmitEphemeral(std::function<void()> job) {
    ephemeralLane().submit(std::move(job));
}

}  // namespace detail

// =============================================================================
// Token firing machinery (shared by CancelToken methods; loop-thread ops use
// subscribe/unsubscribe on the Impl directly for multi-op tokens).
// =============================================================================
namespace {

using TokenImpl = CancelToken::Impl;

void fireHandlerEntries(std::vector<TokenImpl::HandlerEntry> entries) {
    for (auto& entry : entries) {
        if (!entry.fn) continue;
        if (entry.thread == std::this_thread::get_id()) {
            detail::invokeQuietly(entry.fn);
        } else {
            detail::postToMainLoop(
                [fn = std::move(entry.fn)]() mutable { detail::invokeQuietly(fn); });
        }
    }
}

// Disarm the deadline timer if called on the thread that armed it.
void disarmDeadline(const std::shared_ptr<TokenImpl>& impl) {
    EventLoop::TimerId id = 0;
    bool disarmed = false;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (impl->deadlineArmed &&
            impl->deadlineThread == std::this_thread::get_id()) {
            impl->deadlineArmed = false;
            id = impl->deadlineTimerId;
            disarmed = true;
        }
    }
    if (disarmed) currentLoop().cancelTimer(id);
}

// Exactly-once transition. First caller wins (serialized by Impl::mutex);
// kind flips only after the abort reason is stored, so lock-free kind()
// readers never observe Abort with a missing reason.
void fireTokenCancel(const std::shared_ptr<TokenImpl>& impl, CancelKind kind,
                     const std::string& reason) {
    std::vector<TokenImpl::HandlerEntry> toFire;
    bool wasArmed = false;
    EventLoop::TimerId armedId = 0;
    std::thread::id armedThread;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (impl->kind.load(std::memory_order_acquire) != CancelKind::None) return;
        if (kind == CancelKind::Abort) impl->reason = reason;
        impl->kind.store(kind, std::memory_order_release);
        if (impl->handler.fn) toFire.push_back(std::move(impl->handler));
        impl->handler = TokenImpl::HandlerEntry{};
        for (auto& sub : impl->subscribers) {
            toFire.push_back(std::move(sub.second));
        }
        impl->subscribers.clear();
        wasArmed = impl->deadlineArmed;
        armedId = impl->deadlineTimerId;
        armedThread = impl->deadlineThread;
    }
    if (wasArmed) {
        if (armedThread == std::this_thread::get_id()) {
            {
                std::lock_guard<std::mutex> lock(impl->mutex);
                impl->deadlineArmed = false;
            }
            currentLoop().cancelTimer(armedId);
        } else {
            detail::postToMainLoop([impl] { disarmDeadline(impl); });
        }
    }
    fireHandlerEntries(std::move(toFire));
}

// Internal subscription used by the C++ ops below. Registers on the calling
// (loop) thread; fires inline/posted per fireHandlerEntries when the token
// is (already) cancelled. Returns an id for unsubscribeToken (0 = none).
std::uint64_t subscribeToken(const CancelTokenPtr& token, std::function<void()> fn) {
    if (!token || !token->impl_) return 0;
    const std::shared_ptr<TokenImpl> impl = token->impl_;
    TokenImpl::HandlerEntry entry{std::move(fn), std::this_thread::get_id()};
    std::uint64_t id = 0;
    bool cancelled = false;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        id = impl->nextSubId++;
        cancelled = impl->kind.load(std::memory_order_acquire) != CancelKind::None;
        if (!cancelled) {
            impl->subscribers.emplace_back(id, entry);
        }
    }
    if (cancelled) {
        fireHandlerEntries({std::move(entry)});
    }
    return id;
}

void unsubscribeToken(const CancelTokenPtr& token, std::uint64_t id) {
    if (!token || !token->impl_ || id == 0) return;
    const std::shared_ptr<TokenImpl> impl = token->impl_;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& subs = impl->subscribers;
    for (auto it = subs.begin(); it != subs.end(); ++it) {
        if (it->first == id) {
            subs.erase(it);
            return;
        }
    }
}

}  // namespace

CancelToken::CancelToken() : impl_(std::make_shared<Impl>()) {}

void CancelToken::requestAbort(const std::string& reason) {
    if (impl_) fireTokenCancel(impl_, CancelKind::Abort, reason);
}

void CancelToken::requestTimeout() {
    if (impl_) fireTokenCancel(impl_, CancelKind::Timeout, std::string());
}

bool CancelToken::isCancelled() const {
    return impl_ && impl_->kind.load(std::memory_order_acquire) != CancelKind::None;
}

CancelKind CancelToken::kind() const {
    return impl_ ? impl_->kind.load(std::memory_order_acquire) : CancelKind::None;
}

std::string CancelToken::reason() const {
    if (!impl_) return std::string();
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->reason;
}

void CancelToken::armDeadline(double ms) {
    if (!(ms > 0)) return;  // 0/negative/NaN ignored
    if (!impl_) return;
    detail::ensureMainLoopPoster();
    const std::shared_ptr<Impl> impl = impl_;
    const EventLoop::TimerId newId = currentLoop().addTimer(
        static_cast<std::int64_t>(ms),
        // A deadline armed from an AbortSignal.timeout() is still an
        // abort (empty reason), matching AbortSignal semantics: ops fire
        // onAbort and reject "AbortError: aborted". The numeric
        // `timeout:` option keeps its own Timeout kind/message.
        [impl] { fireTokenCancel(impl, CancelKind::Abort, std::string()); });
    EventLoop::TimerId oldId = 0;
    bool hadOld = false;
    bool cancelled = false;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        cancelled = impl->kind.load(std::memory_order_acquire) != CancelKind::None;
        if (!cancelled) {
            hadOld = impl->deadlineArmed;
            oldId = impl->deadlineTimerId;
            impl->deadlineArmed = true;
            impl->deadlineTimerId = newId;
            impl->deadlineThread = std::this_thread::get_id();
        }
    }
    if (cancelled) {
        currentLoop().cancelTimer(newId);
        return;
    }
    if (hadOld) currentLoop().cancelTimer(oldId);
}

void CancelToken::setHandler(std::function<void()> handler) {
    if (!impl_) return;
    const std::shared_ptr<Impl> impl = impl_;
    Impl::HandlerEntry entry{std::move(handler), std::this_thread::get_id()};
    Impl::HandlerEntry toFire;
    bool fireNow = false;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        impl->handler = entry;
        if (impl->kind.load(std::memory_order_acquire) != CancelKind::None) {
            toFire = std::move(impl->handler);
            impl->handler = Impl::HandlerEntry{};
            fireNow = true;
        }
    }
    if (fireNow) fireHandlerEntries({std::move(toFire)});
}

void CancelToken::clearHandler() {
    if (!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->handler = Impl::HandlerEntry{};
}

// =============================================================================
// StatusMap / classifyPoll
// =============================================================================

StatusMap StatusMap::defaults() {
    StatusMap map;
    map.reading = {1};
    map.writing = {2};
    map.done = {0};
    map.failed = {-1};
    return map;
}

namespace {
bool predicateMatches(const std::function<bool(double)>& pred, double code) {
    if (!pred) return false;
    try {
        return pred(code);
    } catch (...) {
        return false;
    }
}
}  // namespace

PollClassification classifyPoll(const StatusMap& map, double code) {
    int matched = 0;
    PollState which = PollState::Failed;
    const auto test = [&](const std::vector<double>& values,
                          const std::vector<std::function<bool(double)>>& preds,
                          PollState state) {
        bool hit = false;
        for (double value : values) {
            if (value == code) {
                hit = true;
                break;
            }
        }
        if (!hit) {
            for (const auto& pred : preds) {
                if (predicateMatches(pred, code)) {
                    hit = true;
                    break;
                }
            }
        }
        if (hit) {
            ++matched;
            which = state;
        }
    };
    test(map.reading, map.readingPredicates, PollState::Reading);
    test(map.writing, map.writingPredicates, PollState::Writing);
    test(map.readWrite, map.readWritePredicates, PollState::ReadWrite);
    test(map.done, map.donePredicates, PollState::Done);
    test(map.failed, map.failedPredicates, PollState::Failed);

    if (matched == 1) return PollClassification{which, true, std::string()};
    if (matched == 0) {
        return PollClassification{PollState::Failed, false,
                                  "std/io: unknown poll status code " +
                                      detail::formatCode(code)};
    }
    return PollClassification{PollState::Failed, false,
                              "std/io: ambiguous poll status code " +
                                  detail::formatCode(code) +
                                  " matches multiple states"};
}

// =============================================================================
// Fd waiter machinery (preserved optimizations: single-waiter fast path in
// onPoll, thread_local states map, 100ms
// closed-fd watcher, single map lookup in waitFdInternal).
// =============================================================================
namespace {

enum class WaitDir { Read, Write, ReadWrite };

struct FdState;

struct WaitOp {
    Promise<void> promise;
    WaitDir dir = WaitDir::Read;
    WaitOptions options;
    FdState* state = nullptr;
    bool settled = false;   // loop thread only; claimed exactly once
    bool retained = false;  // retainExternal taken at registration
    EventLoop::TimerId timerId = 0;
    bool timerArmed = false;
    std::uint64_t tokenSub = 0;
    bool tokenSubActive = false;
};

struct FdState {
    uv_poll_t poll{};
    std::uintptr_t fd = 0;
    std::vector<std::shared_ptr<WaitOp>> waiters;
    // Live subscription counts per direction, so startPoll computes the
    // subscribed union in O(1). ReadWrite waiters count in both.
    std::size_t readWaiters = 0;
    std::size_t writeWaiters = 0;
    int events = 0;
    bool started = false;
    bool closing = false;
};

std::unordered_map<std::uintptr_t, FdState*>& states() {
    // Thread-local: each thread owns one EventLoop and one libuv loop. The map
    // is intentionally leaked for the same reason as `currentLoop()`: its
    // destructor must not run during thread teardown.
    static thread_local auto* table =
        new std::unordered_map<std::uintptr_t, FdState*>();
    return *table;
}

thread_local EventLoop::TimerId watcherId = 0;
thread_local bool watcherActive = false;

void checkClosedFds();

bool fdIsOpen(std::uintptr_t fd) {
#if defined(_WIN32)
    int type = 0;
    int length = sizeof(type);
    if (getsockopt(static_cast<SOCKET>(fd), SOL_SOCKET, SO_TYPE,
                   reinterpret_cast<char*>(&type), &length) == 0) {
        return true;
    }
    return WSAGetLastError() != WSAENOTSOCK;
#else
    errno = 0;
    if (fcntl(static_cast<int>(fd), F_GETFD) != -1) return true;
    return errno != EBADF;
#endif
}

void ensureWatcher() {
    if (watcherActive) return;
    watcherActive = true;
    watcherId = currentLoop().addTimer(100, checkClosedFds);
}

void stopWatcher() {
    if (!watcherActive) return;
    currentLoop().cancelTimer(watcherId);
    watcherActive = false;
    watcherId = 0;
}

void rejectAll(FdState* state, std::string message);
void startPoll(FdState* state);
void idleState(FdState* state);

// --- settle funnel (loop thread) -------------------------------------------
// Every waiter settle claims exactly once here: cancel timer, unsubscribe
// the token, fire the terminal callback then onFinally, releaseExternal
// exactly once, then fulfill/reject. Waiters are detached from their
// FdState by the caller BEFORE settling, so callbacks may safely register
// new waits on the same fd.

enum class WaitHook { Done, Error, Abort, Timeout };

void claimWaitCleanup(WaitOp& op) {
    if (op.timerArmed) {
        currentLoop().cancelTimer(op.timerId);
        op.timerArmed = false;
    }
    if (op.tokenSubActive) {
        unsubscribeToken(op.options.cancel, op.tokenSub);
        op.tokenSubActive = false;
    }
    if (op.retained) {
        currentLoop().releaseExternal();
        op.retained = false;
    }
}

void settleWaitFulfilled(const std::shared_ptr<WaitOp>& op) {
    if (op->settled) return;
    op->settled = true;
    claimWaitCleanup(*op);
    detail::invokeQuietly(op->options.onDone);
    detail::invokeQuietly(op->options.onFinally);
    op->promise.fulfill();
}

void settleWaitRejected(const std::shared_ptr<WaitOp>& op, WaitHook hook,
                        const std::string& message, const Thrown& reason) {
    if (op->settled) return;
    op->settled = true;
    claimWaitCleanup(*op);
    switch (hook) {
        case WaitHook::Error:
            detail::invokeQuietlyErr(op->options.onError, message);
            break;
        case WaitHook::Abort:
            detail::invokeQuietly(op->options.onAbort);
            break;
        case WaitHook::Timeout:
            detail::invokeQuietly(op->options.onTimeout);
            break;
        case WaitHook::Done:
            break;
    }
    detail::invokeQuietly(op->options.onFinally);
    op->promise.rejectWith(reason);
}

// Post-settle housekeeping for a state whose waiters just settled (possibly
// reentrantly re-registered by callbacks). No-ops if a nested settle already
// idled/closed the state.
void afterWaitersSettled(FdState* state) {
    if (state == nullptr || state->closing) return;
    const auto it = states().find(state->fd);
    if (it == states().end() || it->second != state) return;
    if (state->waiters.empty()) {
        idleState(state);
    } else {
        startPoll(state);
    }
}

// Cancel one registered waiter (timeout timer or token handler, loop
// thread): detach it, fix counts, settle rejected, then re-run polling for
// the remaining waiters (or close the idle handle).
void cancelWaiter(const std::shared_ptr<WaitOp>& op, CancelKind kind) {
    if (op->settled) return;
    FdState* state = op->state;
    if (state != nullptr && !state->closing) {
        auto& waiters = state->waiters;
        for (auto it = waiters.begin(); it != waiters.end(); ++it) {
            if (it->get() == op.get()) {
                waiters.erase(it);
                break;
            }
        }
        if ((op->dir == WaitDir::Read || op->dir == WaitDir::ReadWrite) &&
            state->readWaiters > 0) {
            --state->readWaiters;
        }
        if ((op->dir == WaitDir::Write || op->dir == WaitDir::ReadWrite) &&
            state->writeWaiters > 0) {
            --state->writeWaiters;
        }
    }
    const double timeoutMs = op->options.timeoutMs;
    const std::string message =
        detail::cancelMessage(kind, op->options.cancel ? op->options.cancel->reason()
                                                       : std::string(),
                              timeoutMs);
    // For an op-timer timeout the token kind may still be None; the hook is
    // chosen by the firing source (kind), the message by detail helpers.
    settleWaitRejected(op, kind == CancelKind::Timeout ? WaitHook::Timeout
                                                       : WaitHook::Abort,
                       message, Thrown::make(message));
    afterWaitersSettled(state);
}

void checkClosedFds() {
    watcherActive = false;
    watcherId = 0;
    if (states().empty()) return;

    std::vector<FdState*> closed;
    for (const auto& entry : states()) {
        if (!fdIsOpen(entry.first)) closed.push_back(entry.second);
    }
    for (FdState* state : closed) {
        rejectAll(state, "std/io: fd closed while waiting");
    }

    // Re-arm only if no timer was armed meanwhile (a wait registered from a
    // rejection continuation would have armed one via ensureWatcher).
    if (!watcherActive && !states().empty()) {
        watcherActive = true;
        watcherId = currentLoop().addTimer(100, checkClosedFds);
    }
}

bool parseFd(double value, std::uintptr_t& out) {
    if (!(value >= 0.0) || value > 9007199254740991.0) return false;
    if (std::trunc(value) != value) return false;
    out = static_cast<std::uintptr_t>(value);
    return true;
}

void closeState(FdState* state) {
    if (state->closing) return;
    state->closing = true;
    const auto it = states().find(state->fd);
    if (it != states().end() && it->second == state) states().erase(it);
    uv_poll_stop(&state->poll);
    uv_close(reinterpret_cast<uv_handle_t*>(&state->poll), [](uv_handle_t* handle) {
        delete static_cast<FdState*>(handle->data);
    });
    if (states().empty()) stopWatcher();
}

// All waiters settled cleanly: close the handle. Handles are never pooled
// for reuse on a later wait: a uv_poll handle stays bound to the socket it
// was initialized with, and fd numbers are recycled by unrelated sockets
// after close (notably on Windows), so reuse could silently subscribe the
// wrong socket. Fresh initialization per wait is cheap relative to the
// network waits this drives.
void idleState(FdState* state) { closeState(state); }

void rejectAll(FdState* state, std::string message) {
    std::vector<std::shared_ptr<WaitOp>> waiters = std::move(state->waiters);
    state->waiters.clear();
    state->readWaiters = 0;
    state->writeWaiters = 0;
    // Box the reason once: Thrown copies share the box (cp3/core/error.hpp),
    // so N waiters pay one string/box allocation instead of N.
    Thrown reason = Thrown::make(message);
    for (const auto& op : waiters) {
        settleWaitRejected(op, WaitHook::Error, message, reason);
    }
    // Error callbacks above may have registered fresh waits on this fd;
    // only close the state when it is genuinely empty.
    if (state->waiters.empty()) {
        closeState(state);
    } else {
        startPoll(state);
    }
}

void onPoll(uv_poll_t* handle, int status, int events);

void startPoll(FdState* state) {
    if (state->closing) return;
    if (state->waiters.empty()) return;
    int events = (state->readWaiters > 0 ? UV_READABLE : 0) |
                 (state->writeWaiters > 0 ? UV_WRITABLE : 0);
    if (events == 0) {
        // Counts disagreed with the waiter list; recount rather than drop
        // live waiters.
        for (const auto& op : state->waiters) {
            switch (op->dir) {
                case WaitDir::Read:
                    events |= UV_READABLE;
                    break;
                case WaitDir::Write:
                    events |= UV_WRITABLE;
                    break;
                case WaitDir::ReadWrite:
                    events |= UV_READABLE | UV_WRITABLE;
                    break;
            }
        }
    }
    if (events == 0) {
        closeState(state);
        return;
    }
    // Level-triggered subscription: a started handle with unchanged events
    // stays subscribed and libuv itself re-arms/delivers readiness (IOCP on
    // Windows), so no readiness timer is needed or added here - the only
    // periodic check in this module is the 100ms closed-fd watcher.
    if (state->started && events == state->events) return;
    const int rc = uv_poll_start(&state->poll, events, onPoll);
    if (rc != 0) {
        rejectAll(state, std::string("std/io: could not poll fd: ") + uv_strerror(rc));
        return;
    }
    state->started = true;
    state->events = events;
}

bool waiterHit(const WaitOp& op, int events) {
    switch (op.dir) {
        case WaitDir::Read:
            return (events & UV_READABLE) != 0;
        case WaitDir::Write:
            return (events & UV_WRITABLE) != 0;
        case WaitDir::ReadWrite:
            return (events & (UV_READABLE | UV_WRITABLE)) != 0;
    }
    return false;
}

void onPoll(uv_poll_t* handle, int status, int events) {
    FdState* state = static_cast<FdState*>(handle->data);
    if (state == nullptr || state->closing) return;
    // A completion queued before the handle was stopped must not settle
    // anything once its waiters are gone.
    if (state->waiters.empty()) return;

    if (status < 0) {
        rejectAll(state, std::string("std/io: fd poll failed: ") + uv_strerror(status));
        return;
    }
    if ((events & UV_DISCONNECT) != 0) {
        rejectAll(state, "std/io: fd hung up while waiting");
        return;
    }

    // Fast path, the dominant case (pollUntilDone waits one waiter at a
    // time): settle without any vector allocation. A miss leaves the
    // subscription untouched, exactly as startPoll's early return did.
    if (state->waiters.size() == 1) {
        if (!waiterHit(*state->waiters.front(), events)) {
            if (!state->started) startPoll(state);
            return;
        }
        auto only = std::move(state->waiters.front());
        state->waiters.clear();
        state->readWaiters = 0;
        state->writeWaiters = 0;
        settleWaitFulfilled(only);
        afterWaitersSettled(state);
        return;
    }

    // Partition before settling anyone: remaining waiters (in registration
    // order) are back in place before the first fulfilment, and ready
    // waiters settle in registration order. Callbacks may append fresh
    // waiters during the settle loop; afterWaitersSettled then re-polls
    // instead of idling.
    std::vector<std::shared_ptr<WaitOp>> all = std::move(state->waiters);
    state->waiters.clear();
    std::vector<std::shared_ptr<WaitOp>> ready;
    state->readWaiters = 0;
    state->writeWaiters = 0;
    for (auto& op : all) {
        if (waiterHit(*op, events)) {
            ready.push_back(std::move(op));
        } else {
            if (op->dir == WaitDir::Read || op->dir == WaitDir::ReadWrite) {
                ++state->readWaiters;
            }
            if (op->dir == WaitDir::Write || op->dir == WaitDir::ReadWrite) {
                ++state->writeWaiters;
            }
            state->waiters.push_back(std::move(op));
        }
    }

    for (const auto& op : ready) {
        settleWaitFulfilled(op);
    }
    afterWaitersSettled(state);
}

Promise<void> waitFdInternal(double fdNumber, WaitDir dir, WaitOptions options) {
    detail::ensureMainLoopPoster();

    // Pre-cancelled token: register nothing, fire abort/timeout + finally
    // (no onStart), reject with the cancellation message.
    if (options.cancel && options.cancel->isCancelled()) {
        const CancelKind kind = options.cancel->kind();
        const std::string message = detail::cancelMessage(
            kind, options.cancel->reason(), options.timeoutMs);
        if (kind == CancelKind::Timeout) {
            detail::invokeQuietly(options.onTimeout);
        } else {
            detail::invokeQuietly(options.onAbort);
        }
        detail::invokeQuietly(options.onFinally);
        return Promise<void>::reject(Thrown::make(std::move(message)));
    }

    std::uintptr_t fd = 0;
    if (!parseFd(fdNumber, fd)) {
        detail::invokeQuietlyErr(options.onError, "std/io: invalid fd");
        detail::invokeQuietly(options.onFinally);
        return Promise<void>::reject(
            Thrown::make(std::string("std/io: invalid fd")));
    }

    void* loop = uv::loopHandle();
    if (loop == nullptr) {
        detail::invokeQuietlyErr(options.onError, "std/io: libuv loop is unavailable");
        detail::invokeQuietly(options.onFinally);
        return Promise<void>::reject(
            Thrown::make(std::string("std/io: libuv loop is unavailable")));
    }

    // One map lookup whether the fd is already active (the found state) or
    // new (inserted first, filled in below; erased again if init fails).
    const auto [it, inserted] = states().try_emplace(fd, nullptr);
    FdState* state = it->second;

    if (inserted) {
        if (state == nullptr) {
            state = new FdState;
            state->fd = fd;
            int rc = 0;
#if defined(_WIN32)
            rc = uv_poll_init_socket(static_cast<uv_loop_t*>(loop), &state->poll,
                                     static_cast<uv_os_sock_t>(fd));
#else
            rc = uv_poll_init(static_cast<uv_loop_t*>(loop), &state->poll,
                              static_cast<int>(fd));
#endif
            if (rc != 0) {
                delete state;
                states().erase(it);
                const std::string message =
                    std::string("std/io: invalid fd: ") + uv_strerror(rc);
                detail::invokeQuietlyErr(options.onError, message);
                detail::invokeQuietly(options.onFinally);
                return Promise<void>::reject(Thrown::make(message));
            }
            state->poll.data = state;
        }
        it->second = state;
    }

    auto op = std::make_shared<WaitOp>();
    op->dir = dir;
    op->options = std::move(options);
    op->state = state;
    state->waiters.push_back(op);
    if (dir == WaitDir::Read || dir == WaitDir::ReadWrite) {
        ++state->readWaiters;
    }
    if (dir == WaitDir::Write || dir == WaitDir::ReadWrite) {
        ++state->writeWaiters;
    }
    currentLoop().retainExternal();
    op->retained = true;
    ensureWatcher();
    // onStart fires only now that the wait is actually registered.
    detail::invokeQuietly(op->options.onStart);

    if (op->options.timeoutMs > 0 && !op->settled) {
        op->timerId = currentLoop().addTimer(
            static_cast<std::int64_t>(op->options.timeoutMs),
            [op] { cancelWaiter(op, CancelKind::Timeout); });
        op->timerArmed = true;
    }
    if (op->options.cancel && !op->settled) {
        const CancelTokenPtr token = op->options.cancel;
        op->tokenSub = subscribeToken(token, [op, token] {
            cancelWaiter(op, token->kind());
        });
        op->tokenSubActive = true;
    }
    // A subscribe-time cancellation (raced foreign abort) settles inline
    // and cancelWaiter already did the state housekeeping; do not poll a
    // closed state again.
    if (op->settled) return op->promise;

    startPoll(state);
    return op->promise;
}

// =============================================================================
// pollUntilDone (object form) state
// =============================================================================

struct PollOpState {
    PollOptions options;
    CancelTokenPtr linked;
    std::uint64_t userSub = 0;
    bool userSubActive = false;
    EventLoop::TimerId timerId = 0;
    bool timerArmed = false;
    bool retained = false;
    bool cleanedUp = false;
};

void cleanupPollOp(const std::shared_ptr<PollOpState>& op) {
    if (op->cleanedUp) return;
    op->cleanedUp = true;
    if (op->timerArmed) {
        currentLoop().cancelTimer(op->timerId);
        op->timerArmed = false;
    }
    if (op->userSubActive) {
        unsubscribeToken(op->options.cancel, op->userSub);
        op->userSubActive = false;
    }
    if (op->retained) {
        currentLoop().releaseExternal();
        op->retained = false;
    }
}

// =============================================================================
// waitUntil state machine
// =============================================================================

struct WaitUntilOpState {
    Promise<void> promise;
    WaitUntilOptions options;
    CancelTokenPtr linked;
    std::uint64_t userSub = 0;
    bool userSubActive = false;
    EventLoop::TimerId intervalTimer = 0;
    EventLoop::TimerId timeoutTimer = 0;
    bool intervalArmed = false;
    bool timeoutArmed = false;
    bool settled = false;
    bool retained = false;
    double interval = 5;
    double maxInterval = 5;
    double multiplier = 1;
};

enum class WaitUntilOutcome { Done, Error, Abort, Timeout };

void settleWaitUntil(const std::shared_ptr<WaitUntilOpState>& op,
                     WaitUntilOutcome outcome, const std::string& message) {
    if (op->settled) return;
    op->settled = true;
    if (op->intervalArmed) {
        currentLoop().cancelTimer(op->intervalTimer);
        op->intervalArmed = false;
    }
    if (op->timeoutArmed) {
        currentLoop().cancelTimer(op->timeoutTimer);
        op->timeoutArmed = false;
    }
    if (op->userSubActive) {
        unsubscribeToken(op->options.cancel, op->userSub);
        op->userSubActive = false;
    }
    switch (outcome) {
        case WaitUntilOutcome::Done:
            detail::invokeQuietly(op->options.onDone);
            break;
        case WaitUntilOutcome::Error:
            detail::invokeQuietlyErr(op->options.onError, message);
            break;
        case WaitUntilOutcome::Abort:
            detail::invokeQuietly(op->options.onAbort);
            break;
        case WaitUntilOutcome::Timeout:
            detail::invokeQuietly(op->options.onTimeout);
            break;
    }
    detail::invokeQuietly(op->options.onFinally);
    if (op->retained) {
        currentLoop().releaseExternal();
        op->retained = false;
    }
    if (outcome == WaitUntilOutcome::Done) {
        op->promise.fulfill();
    } else {
        op->promise.rejectWith(Thrown::make(message));
    }
}

void settleWaitUntilCancelled(const std::shared_ptr<WaitUntilOpState>& op) {
    const CancelKind kind = op->linked ? op->linked->kind() : CancelKind::None;
    if (kind == CancelKind::None) return;
    settleWaitUntil(op,
                    kind == CancelKind::Timeout ? WaitUntilOutcome::Timeout
                                                 : WaitUntilOutcome::Abort,
                    detail::cancelMessage(kind, op->linked->reason(),
                                          op->options.timeoutMs));
}

void waitUntilStep(const std::shared_ptr<WaitUntilOpState>& op);

void waitUntilStep(const std::shared_ptr<WaitUntilOpState>& op) {
    if (op->settled) return;
    if (op->linked && op->linked->isCancelled()) {
        settleWaitUntilCancelled(op);
        return;
    }
    bool result = false;
    try {
        result = op->options.check();
    } catch (const Thrown& e) {
        settleWaitUntil(op, WaitUntilOutcome::Error, detail::thrownMessage(e));
        return;
    } catch (const std::exception& e) {
        settleWaitUntil(op, WaitUntilOutcome::Error,
                        e.what() && *e.what() ? std::string(e.what())
                                              : std::string("std/io: waitUntil check failed"));
        return;
    } catch (...) {
        settleWaitUntil(op, WaitUntilOutcome::Error, "std/io: waitUntil check failed");
        return;
    }
    detail::invokeQuietlyValue<bool>(op->options.onPoll, result);
    if (op->settled) return;  // onPoll (or check) cancelled the op inline
    if (result) {
        settleWaitUntil(op, WaitUntilOutcome::Done, std::string());
        return;
    }
    if (op->linked && op->linked->isCancelled()) {
        settleWaitUntilCancelled(op);
        return;
    }
    op->intervalTimer = currentLoop().addTimer(
        static_cast<std::int64_t>(op->interval),
        [op] { waitUntilStep(op); });
    op->intervalArmed = true;
    double next = op->interval * op->multiplier;
    if (next > op->maxInterval) next = op->maxInterval;
    op->interval = next;
}

}  // namespace

// =============================================================================
// Public waits
// =============================================================================

Promise<void> waitReadable(double fd) {
    return waitFdInternal(fd, WaitDir::Read, WaitOptions{});
}

Promise<void> waitWritable(double fd) {
    return waitFdInternal(fd, WaitDir::Write, WaitOptions{});
}

Promise<void> waitReadable(double fd, WaitOptions options) {
    return waitFdInternal(fd, WaitDir::Read, std::move(options));
}

Promise<void> waitWritable(double fd, WaitOptions options) {
    return waitFdInternal(fd, WaitDir::Write, std::move(options));
}

Promise<void> waitReadWrite(double fd, WaitOptions options) {
    return waitFdInternal(fd, WaitDir::ReadWrite, std::move(options));
}

// =============================================================================
// pollUntilDone - legacy 2-arg form (exact historical behavior/messages)
// =============================================================================

Promise<void> pollUntilDone(std::function<double()> getSocket,
                            std::function<double()> checkProgress) {
    return detail::startPoll(std::move(getSocket), std::move(checkProgress));
}

Promise<void> detail::continuePoll(double state, std::function<double()> getSocket,
                                   std::function<double()> checkProgress) {
    while (true) {
        if (state == POLL_READING) {
            co_await awaitValue(waitReadable(getSocket()));
        } else if (state == POLL_WRITING) {
            co_await awaitValue(waitWritable(getSocket()));
        } else if (state == POLL_FAILED) {
            throw Thrown::make(std::string("std/io: pollUntilDone failed"));
        } else {
            throw Thrown::make(
                std::string("std/io: pollUntilDone returned an unknown state"));
        }
        state = checkProgress();
        if (state == POLL_DONE) co_return;
    }
}

// =============================================================================
// pollUntilDone - object form. One op-scoped timer + one internal linked
// token: the inner fd waits subscribe to the linked token, so abort/timeout
// interrupts the inner wait itself, not just the next poll iteration.
// =============================================================================

Promise<void> pollUntilDone(PollOptions options) {
    detail::ensureMainLoopPoster();

    auto op = std::make_shared<PollOpState>();
    op->options = std::move(options);

    PollOptions& opts = op->options;
    if (opts.cancel && opts.cancel->isCancelled()) {
        const CancelKind kind = opts.cancel->kind();
        const std::string message =
            detail::cancelMessage(kind, opts.cancel->reason(), opts.timeoutMs);
        if (kind == CancelKind::Timeout) {
            detail::invokeQuietly(opts.onTimeout);
        } else {
            detail::invokeQuietly(opts.onAbort);
        }
        detail::invokeQuietly(opts.onFinally);
        throw Thrown::make(std::move(message));
    }

    op->linked = std::make_shared<CancelToken>();
    currentLoop().retainExternal();
    op->retained = true;

    const auto throwCancelled = [&]() -> void {
        const CancelKind kind = op->linked->kind();
        const std::string message = detail::cancelMessage(
            kind, op->linked->reason(), opts.timeoutMs);
        if (kind == CancelKind::Timeout) {
            detail::invokeQuietly(opts.onTimeout);
        } else {
            detail::invokeQuietly(opts.onAbort);
        }
        detail::invokeQuietly(opts.onFinally);
        cleanupPollOp(op);
        throw Thrown::make(std::move(message));
    };
    const auto throwError = [&](const std::string& message) -> void {
        detail::invokeQuietlyErr(opts.onError, message);
        detail::invokeQuietly(opts.onFinally);
        cleanupPollOp(op);
        throw Thrown::make(message);
    };

    detail::invokeQuietly(opts.onStart);
    if (opts.cancel) {
        const CancelTokenPtr user = opts.cancel;
        const CancelTokenPtr linked = op->linked;
        op->userSub = subscribeToken(user, [user, linked] {
            if (user->kind() == CancelKind::Timeout) {
                linked->requestTimeout();
            } else {
                linked->requestAbort(user->reason());
            }
        });
        op->userSubActive = true;
    }
    if (opts.timeoutMs > 0) {
        op->timerId = currentLoop().addTimer(
            static_cast<std::int64_t>(opts.timeoutMs),
            [op, linked = op->linked] {
                op->timerArmed = false;
                linked->requestTimeout();
            });
        op->timerArmed = true;
    }

    while (true) {
        if (op->linked->isCancelled()) {
            throwCancelled();
        }
        double code = 0;
        try {
            code = opts.poll();
        } catch (const Thrown& e) {
            throwError(detail::thrownMessage(e));
        } catch (const std::exception& e) {
            throwError(e.what() && *e.what()
                           ? std::string(e.what())
                           : std::string("std/io: poll failed"));
        } catch (...) {
            throwError("std/io: poll failed");
        }
        detail::invokeQuietlyValue<double>(opts.onPoll, code);

        const PollClassification classified = classifyPoll(opts.status, code);
        if (!classified.ok) {
            throwError(classified.error);
        }
        if (classified.state == PollState::Done) {
            detail::invokeQuietlyValue<double>(opts.onDone, code);
            detail::invokeQuietly(opts.onFinally);
            cleanupPollOp(op);
            co_return;
        }
        if (classified.state == PollState::Failed) {
            throwError("std/io: poll failed with code " + detail::formatCode(code));
        }

        double fd = 0;
        try {
            fd = opts.socket();
        } catch (const Thrown& e) {
            throwError(detail::thrownMessage(e));
        } catch (const std::exception& e) {
            throwError(e.what() && *e.what()
                           ? std::string(e.what())
                           : std::string("std/io: poll failed"));
        } catch (...) {
            throwError("std/io: poll failed");
        }

        WaitDir dir = WaitDir::Read;
        if (classified.state == PollState::Reading) {
            detail::invokeQuietly(opts.onReading);
            dir = WaitDir::Read;
        } else if (classified.state == PollState::Writing) {
            detail::invokeQuietly(opts.onWriting);
            dir = WaitDir::Write;
        } else {
            dir = WaitDir::ReadWrite;  // no onReading/onWriting for ReadWrite
        }

        WaitOptions inner;
        inner.cancel = op->linked;
        try {
            co_await awaitValue(waitFdInternal(fd, dir, std::move(inner)));
        } catch (const Thrown& e) {
            if (op->linked->isCancelled()) {
                throwCancelled();
            }
            throwError(detail::thrownMessage(e));
        } catch (const std::exception& e) {
            if (op->linked->isCancelled()) {
                throwCancelled();
            }
            throwError(e.what() && *e.what() ? std::string(e.what())
                                             : std::string("std/io: poll failed"));
        } catch (...) {
            if (op->linked->isCancelled()) {
                throwCancelled();
            }
            throwError("std/io: poll failed");
        }
    }
}

// =============================================================================
// waitUntil
// =============================================================================

Promise<void> waitUntil(WaitUntilOptions options) {
    detail::ensureMainLoopPoster();

    if (options.cancel && options.cancel->isCancelled()) {
        const CancelKind kind = options.cancel->kind();
        const std::string message = detail::cancelMessage(
            kind, options.cancel->reason(), options.timeoutMs);
        if (kind == CancelKind::Timeout) {
            detail::invokeQuietly(options.onTimeout);
        } else {
            detail::invokeQuietly(options.onAbort);
        }
        detail::invokeQuietly(options.onFinally);
        return Promise<void>::reject(Thrown::make(std::move(message)));
    }

    auto op = std::make_shared<WaitUntilOpState>();
    op->options = std::move(options);
    op->interval = op->options.initialIntervalMs;
    op->maxInterval = op->options.maxIntervalMs < op->options.initialIntervalMs
                          ? op->options.initialIntervalMs
                          : op->options.maxIntervalMs;
    op->multiplier = op->options.multiplier < 1 ? 1 : op->options.multiplier;
    op->linked = std::make_shared<CancelToken>();

    currentLoop().retainExternal();
    op->retained = true;

    // Linked settle subscriber first: a user abort forwarded below settles
    // the op (cancelling any pending interval/timeout timer) immediately.
    subscribeToken(op->linked, [op] { settleWaitUntilCancelled(op); });
    if (op->options.cancel) {
        const CancelTokenPtr user = op->options.cancel;
        const CancelTokenPtr linked = op->linked;
        op->userSub = subscribeToken(user, [user, linked] {
            if (user->kind() == CancelKind::Timeout) {
                linked->requestTimeout();
            } else {
                linked->requestAbort(user->reason());
            }
        });
        op->userSubActive = true;
    }
    if (!op->settled) {
        if (op->options.timeoutMs > 0) {
            const CancelTokenPtr linked = op->linked;
            op->timeoutTimer = currentLoop().addTimer(
                static_cast<std::int64_t>(op->options.timeoutMs),
                [linked] { linked->requestTimeout(); });
            op->timeoutArmed = true;
        }
        detail::invokeQuietly(op->options.onStart);
        waitUntilStep(op);
    }
    return op->promise;
}

}  // namespace cp3::runtime::io
