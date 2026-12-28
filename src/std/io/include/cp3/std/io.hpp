// =============================================================================
// cp3/std/io.hpp - `std/io` non-blocking fd readiness + async op primitives.
//
// OWNERSHIP: the std/io family (src/std/io/**). This is the generated-code
// contract for the reactor primitives. Generated programs include it only when
// they import "std/io".
//
// Threading model (load-bearing assumption): std/io ops are created on the
// CP3 main thread, which owns the shared per-thread libuv loop
// (cp3/async/uv_loop.hpp). Cross-thread completions (native threads, blocking
// workers, foreign `requestAbort` calls) are funnelled back to that loop
// thread via `detail::postToMainLoop`; every settle path runs on the loop
// thread, so no op state needs cross-thread locking beyond the atomic
// TerminalGuard / CancelToken kind.
//
// `fd` is a native socket descriptor (int on POSIX, SOCKET on Windows) in
// the `number` exact-integer range.
// =============================================================================
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "cp3/async/promise.hpp"
#include "cp3/core/runtime.hpp"

namespace cp3::runtime::io {

// `checkProgress` result values for the legacy 2-arg `pollUntilDone`.
inline constexpr double POLL_READING = 1;
inline constexpr double POLL_WRITING = 2;
inline constexpr double POLL_DONE = 0;
inline constexpr double POLL_FAILED = -1;

// =============================================================================
// Cancellation
// =============================================================================

enum class CancelKind { None, Abort, Timeout };

// A thread-safe, exactly-once cancellation token. `requestAbort` /
// `requestTimeout` may be called from ANY thread; the first request wins.
// The registered handler (set by runtime ops on the loop thread) fires
// exactly once: inline when the requesting thread is the loop thread that
// set it, otherwise posted to that loop via `detail::postToMainLoop`.
class CancelToken {
public:
    CancelToken();
    void requestAbort(const std::string& reason); // any thread, exactly-once
    void requestTimeout();
    bool isCancelled() const;
    CancelKind kind() const;
    std::string reason() const;
    // Loop thread only. 0/negative ignored. Schedules an abort (empty
    // reason) after `ms` — this backs AbortSignal.timeout(), whose firing
    // is an abort, not an op timeout; cancelled if the token fires first.
    void armDeadline(double ms);
    // Internal, used by runtime ops (loop thread). If the token is already
    // cancelled, the handler fires on set.
    void setHandler(std::function<void()> handler);
    void clearHandler();
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

using CancelTokenPtr = std::shared_ptr<CancelToken>;

// =============================================================================
// detail helpers (header-visible so the templates below can use them)
// =============================================================================
namespace detail {

// Run `fn` on the loop thread that called `ensureMainLoopPoster()` (the CP3
// main thread in our usage). Thread-safe. One lazily-created uv_async per
// poster target + a mutex queue; `fn` is ALWAYS queued via uv_async (never
// run inline) to avoid reentrancy surprises. Calls made before any poster
// exists are queued as pending and flushed when `ensureMainLoopPoster()`
// first runs on the loop thread.
void postToMainLoop(std::function<void()> fn);

// Capture the calling thread's libuv loop as the target of
// `postToMainLoop`. Idempotent; first caller wins. Entry points call this
// on the (main) loop thread before registering token handlers.
void ensureMainLoopPoster();

// Exactly-once terminal claim for an async op, plus an execution-begin
// claim for queued work. The terminal claim may happen on any thread
// (executor callbacks, worker threads); the settle itself is then posted
// to the loop thread. `tryStart` (worker thread, at dequeue/execution
// begin) fails if the terminal already claimed - e.g. a timeout/abort
// that fired while the job was still queued - so queued-cancelled work
// never executes. If execution claims first, a later terminal claim still
// settles the promise and the running work's result is discarded.
struct TerminalGuard {
    std::atomic<bool> claimed{false};
    std::atomic<bool> started{false};
    bool tryClaim() noexcept {
        return !claimed.exchange(true, std::memory_order_acq_rel);
    }
    bool isClaimed() const noexcept {
        return claimed.load(std::memory_order_acquire);
    }
    bool tryStart() noexcept {
        if (claimed.load(std::memory_order_acquire)) return false;
        bool expected = false;
        if (!started.compare_exchange_strong(expected, true,
                                             std::memory_order_acq_rel)) {
            return false;
        }
        return !claimed.load(std::memory_order_acquire);
    }
    bool hasStarted() const noexcept {
        return started.load(std::memory_order_acquire);
    }
};

// Invoke a user callback, swallowing Thrown/std::exception (a throwing
// callback must never crash the loop).
inline void invokeQuietly(const std::function<void()>& fn) noexcept {
    if (!fn) return;
    try {
        fn();
    } catch (...) {
    }
}
inline void invokeQuietlyErr(const std::function<void(const std::string&)>& fn,
                             const std::string& msg) noexcept {
    if (!fn) return;
    try {
        fn(msg);
    } catch (...) {
    }
}
template <typename T>
inline void invokeQuietlyValue(const std::function<void(T)>& fn, T value) noexcept {
    if (!fn) return;
    try {
        fn(std::move(value));
    } catch (...) {
    }
}

// Human message for a Thrown / std::exception pair (defined in runtime.cpp).
std::string thrownMessage(const Thrown& thrown);
// Compact number formatting: integers without a decimal point.
std::string formatCode(double value);
// "std/io: timed out after <ms> ms" / "AbortError: <reason|aborted>".
std::string cancelMessage(CancelKind kind, const std::string& reason, double timeoutMs);

// Persistent blocking-work pool (defined in runtime.cpp; the pool is leaked
// on purpose - see runtime.cpp).
void blockingEnsureSize(int n);
void blockingSubmit(std::function<void()> job);
// Ephemeral lane (workers <= 0): at most one job running at a time, excess
// calls queue FIFO (defined in runtime.cpp). Never spawns unbounded threads.
void blockingSubmitEphemeral(std::function<void()> job);

// `std::function<void(T)>` for a value callback, with the void case spelled
// `std::function<void()>`: substituting T=void into a parameter list is
// ill-formed (a literal `(void)` parses as no parameters, a substituted
// `void` type does not). For every non-void T this is exactly
// `std::function<void(T)>`.
template <typename T, bool IsVoid = std::is_void_v<T>>
struct ValueCallback;
template <typename T>
struct ValueCallback<T, false> {
    using type = std::function<void(T)>;
};
template <typename T>
struct ValueCallback<T, true> {
    using type = std::function<void()>;
};
template <typename T>
using ValueCallbackFn = typename ValueCallback<T>::type;

// Executor-side callback spellings: CP3 functions return `Undefined`, and
// codegen declares the executor lambda's resolve/reject parameters with
// exactly these types, so `fromCallback`'s executor parameter must accept
// Undefined-returning callbacks (the void case stays nullary).
template <typename T, bool IsVoid = std::is_void_v<T>>
struct ExecutorValue;
template <typename T>
struct ExecutorValue<T, false> {
    using type = std::function<Undefined(T)>;
};
template <typename T>
struct ExecutorValue<T, true> {
    using type = std::function<Undefined()>;
};
template <typename T>
using ExecutorValueFn = typename ExecutorValue<T>::type;
using ExecutorErrorFn = std::function<Undefined(std::string)>;

// Build a per-op linked token: `user` (if any) forwards its kind/reason into
// the linked token, and an op-scoped loop timer (when timeoutMs > 0) fires
// linked timeout. `onCancel(kind, reason)` runs on the loop thread when
// either source fires. The caller stores the returned token in its op state
// and calls `clearHandler()` on it at settle (which also breaks the
// handler->op capture cycle while the op is pending).
template <typename F>
inline CancelTokenPtr makeLinkedToken(const CancelTokenPtr& user, double timeoutMs,
                                      EventLoop::TimerId& timerId, bool& timerArmed,
                                      F&& onCancel) {
    timerId = 0;
    timerArmed = false;
    auto linked = std::make_shared<CancelToken>();
    linked->setHandler([linked, fn = std::forward<F>(onCancel)]() mutable {
        fn(linked->kind(), linked->reason());
    });
    if (user) {
        user->setHandler([user, linked] {
            if (user->kind() == CancelKind::Timeout) {
                linked->requestTimeout();
            } else {
                linked->requestAbort(user->reason());
            }
        });
    }
    if (timeoutMs > 0) {
        timerId = currentLoop().addTimer(static_cast<std::int64_t>(timeoutMs),
                                         [linked] { linked->requestTimeout(); });
        timerArmed = true;
    }
    return linked;
}

}  // namespace detail

// =============================================================================
// Poll status mapping
// =============================================================================

struct StatusMap {
    std::vector<double> reading, writing, readWrite, done, failed;
    std::vector<std::function<bool(double)>> readingPredicates, writingPredicates,
        readWritePredicates, donePredicates, failedPredicates;
    static StatusMap defaults(); // reading{1} writing{2} done{0} failed{-1}
};

enum class PollState { Reading, Writing, ReadWrite, Done, Failed };

struct PollClassification {
    PollState state;
    bool ok;
    std::string error;
};

// Collect matched categories (value list OR any predicate true). Exactly one
// category -> ok. Zero -> "unknown poll status code <code>". More than one ->
// "ambiguous poll status code <code> matches multiple states".
PollClassification classifyPoll(const StatusMap& map, double code);

// =============================================================================
// Fd readiness waits
// =============================================================================

struct WaitOptions {
    double timeoutMs = 0;
    CancelTokenPtr cancel;
    std::function<void()> onStart, onDone, onTimeout, onAbort, onFinally;
    std::function<void(const std::string&)> onError;
};

Promise<void> waitReadable(double fd);
Promise<void> waitWritable(double fd);
Promise<void> waitReadable(double fd, WaitOptions options);
Promise<void> waitWritable(double fd, WaitOptions options);
Promise<void> waitReadWrite(double fd, WaitOptions options);

// =============================================================================
// pollUntilDone (object form) + legacy 2-arg form
// =============================================================================

struct PollOptions {
    std::function<double()> socket;
    std::function<double()> poll;
    StatusMap status = StatusMap::defaults();
    double timeoutMs = 0;
    CancelTokenPtr cancel;
    std::function<void()> onStart, onReading, onWriting, onTimeout, onAbort, onFinally;
    std::function<void(double)> onPoll, onDone;
    std::function<void(const std::string&)> onError;
};

Promise<void> pollUntilDone(PollOptions options);

// Legacy helper, exact historical behavior/messages:
//   state = checkProgress()
//   DONE -> resolve, FAILED -> reject "std/io: pollUntilDone failed",
//   READING -> await waitReadable(getSocket()),
//   WRITING -> await waitWritable(getSocket()),
//   otherwise -> reject "std/io: pollUntilDone returned an unknown state".
Promise<void> pollUntilDone(std::function<double()> getSocket,
                            std::function<double()> checkProgress);

namespace detail {
Promise<void> continuePoll(double state, std::function<double()> getSocket,
                           std::function<double()> checkProgress);

// A protocol reader can have several results buffered after a single wake.
// Only a real wait needs to keep the callbacks in a coroutine frame. A
// resolved promise still resumes its awaiter through the microtask queue.
template <class Socket, class Progress>
Promise<void> startPoll(Socket getSocket, Progress checkProgress) {
    try {
        const double state = checkProgress();
        if (state == POLL_DONE) return Promise<void>::resolve();
        return continuePoll(state, std::move(getSocket), std::move(checkProgress));
    } catch (...) {
        // Preserve the eager coroutine's rejection semantics for the first call.
        Promise<void> result;
        ::cp3::runtime::detail::boxCurrentException(result.sharedState());
        return result;
    }
}
}  // namespace detail

// Named CP3 callbacks retain their numeric result type. Don't wrap a
// std::function<i32()> in a second std::function<double()> just to poll once.
template <class S, class P>
    requires (std::is_arithmetic_v<S> && std::is_arithmetic_v<P>)
Promise<void> pollUntilDone(std::function<S()> getSocket,
                            std::function<P()> checkProgress) {
    return detail::startPoll(std::move(getSocket), std::move(checkProgress));
}

// =============================================================================
// waitUntil
// =============================================================================

struct WaitUntilOptions {
    std::function<bool()> check;
    double initialIntervalMs = 5, maxIntervalMs = 5, multiplier = 1;
    double timeoutMs = 0;
    CancelTokenPtr cancel;
    std::function<void()> onStart, onDone, onTimeout, onAbort, onFinally;
    std::function<void(bool)> onPoll;
    std::function<void(const std::string&)> onError;
};

Promise<void> waitUntil(WaitUntilOptions options);

// =============================================================================
// fromCallback
// =============================================================================

template <typename T>
struct CallbackOptions {
    double timeoutMs = 0;
    CancelTokenPtr cancel;
    std::function<void()> onStart, onTimeout, onAbort, onFinally;
    detail::ValueCallbackFn<T> onDone;
    std::function<void(const std::string&)> onError;
};

// `executor(resolve, reject)` is invoked synchronously on the calling
// (loop) thread. resolve/reject are thread-safe: the first claim wins, the
// settle is posted to the loop thread (terminal callback, then onFinally,
// then promise settlement). A pre-cancelled token rejects without invoking
// the executor. Later resolve/reject calls after a timeout/abort settle are
// dropped.
template <typename T>
Promise<T> fromCallback(
    std::function<void(detail::ExecutorValueFn<T>, detail::ExecutorErrorFn)>
        executor,
    CallbackOptions<T> options) {
    detail::ensureMainLoopPoster();

    struct State {
        Promise<T> promise = Promise<T>::pending();
        CallbackOptions<T> options;
        CancelTokenPtr linked;
        std::shared_ptr<detail::TerminalGuard> guard =
            std::make_shared<detail::TerminalGuard>();
        EventLoop::TimerId timerId = 0;
        bool timerArmed = false;
        bool retained = false;
    };
    auto state = std::make_shared<State>();
    state->options = std::move(options);

    if (state->options.cancel && state->options.cancel->isCancelled()) {
        const CancelKind kind = state->options.cancel->kind();
        const std::string msg = detail::cancelMessage(
            kind, state->options.cancel->reason(), state->options.timeoutMs);
        if (kind == CancelKind::Timeout) {
            detail::invokeQuietly(state->options.onTimeout);
        } else {
            detail::invokeQuietly(state->options.onAbort);
        }
        detail::invokeQuietly(state->options.onFinally);
        return Promise<T>::reject(Thrown::make(std::move(msg)));
    }

    // Loop-thread settle bodies. settleErrorClaimed assumes the guard was
    // already claimed by the caller.
    auto settleErrorClaimed = [state](const std::string& msg, CancelKind kind) {
        if (state->timerArmed) {
            currentLoop().cancelTimer(state->timerId);
            state->timerArmed = false;
        }
        if (state->linked) state->linked->clearHandler();
        if (kind == CancelKind::Timeout) {
            detail::invokeQuietly(state->options.onTimeout);
        } else if (kind == CancelKind::Abort) {
            detail::invokeQuietly(state->options.onAbort);
        } else {
            detail::invokeQuietlyErr(state->options.onError, msg);
        }
        detail::invokeQuietly(state->options.onFinally);
        if (state->retained) {
            currentLoop().releaseExternal();
            state->retained = false;
        }
        state->promise.rejectWith(Thrown::make(msg));
    };
    auto settleErrorOnLoop = [state, settleErrorClaimed](const std::string& msg,
                                                          CancelKind kind) {
        if (!state->guard->tryClaim()) return;
        settleErrorClaimed(msg, kind);
    };
    // Claim on the calling thread, settle on the loop thread.
    auto postError = [state, settleErrorClaimed](std::string msg, CancelKind kind) {
        if (!state->guard->tryClaim()) return;
        detail::postToMainLoop(
            [settleErrorClaimed, msg = std::move(msg), kind] {
                settleErrorClaimed(msg, kind);
            });
    };

    if (state->options.cancel || state->options.timeoutMs > 0) {
        state->linked = detail::makeLinkedToken(
            state->options.cancel, state->options.timeoutMs, state->timerId,
            state->timerArmed,
            [state, settleErrorOnLoop](CancelKind kind, const std::string& reason) {
                settleErrorOnLoop(
                    detail::cancelMessage(kind, reason, state->options.timeoutMs),
                    kind);
            });
    }

    currentLoop().retainExternal();
    state->retained = true;
    detail::invokeQuietly(state->options.onStart);

    detail::ExecutorErrorFn rejectFn =
        [postError](std::string msg) -> Undefined {
        postError(std::move(msg), CancelKind::None);
        return Undefined{};
    };

    detail::ValueCallbackFn<T> resolveFn;
    if constexpr (std::is_void_v<T>) {
        resolveFn = [state] {
            if (!state->guard->tryClaim()) return;
            detail::postToMainLoop([state] {
                if (state->timerArmed) {
                    currentLoop().cancelTimer(state->timerId);
                    state->timerArmed = false;
                }
                if (state->linked) state->linked->clearHandler();
                detail::invokeQuietly(state->options.onDone);
                detail::invokeQuietly(state->options.onFinally);
                if (state->retained) {
                    currentLoop().releaseExternal();
                    state->retained = false;
                }
                state->promise.fulfill();
            });
        };
    } else {
        resolveFn = [state](T value) mutable {
            if (!state->guard->tryClaim()) return;
            detail::postToMainLoop([state, value = std::move(value)]() mutable {
                if (state->timerArmed) {
                    currentLoop().cancelTimer(state->timerId);
                    state->timerArmed = false;
                }
                if (state->linked) state->linked->clearHandler();
                detail::invokeQuietlyValue<T>(state->options.onDone, value);
                detail::invokeQuietly(state->options.onFinally);
                if (state->retained) {
                    currentLoop().releaseExternal();
                    state->retained = false;
                }
                state->promise.fulfill(std::move(value));
            });
        };
    }

    // Adapt the internal void-returning settle functions to the
    // Undefined-returning executor callback spellings.
    detail::ExecutorValueFn<T> executorResolve;
    if constexpr (std::is_void_v<T>) {
        executorResolve = [resolveFn]() mutable -> Undefined {
            resolveFn();
            return Undefined{};
        };
    } else {
        executorResolve = [resolveFn](T value) mutable -> Undefined {
            resolveFn(std::move(value));
            return Undefined{};
        };
    }

    try {
        executor(std::move(executorResolve), std::move(rejectFn));
    } catch (const Thrown& e) {
        postError(detail::thrownMessage(e), CancelKind::None);
    } catch (const std::exception& e) {
        postError(e.what() && *e.what() ? std::string(e.what())
                                        : std::string("std/io: callback executor failed"),
                  CancelKind::None);
    } catch (...) {
        postError(std::string("std/io: callback executor failed"), CancelKind::None);
    }
    return state->promise;
}

// =============================================================================
// runBlocking
// =============================================================================

template <typename T>
struct BlockingOptions {
    // Maximum concurrent jobs. 0 = ephemeral (one job at a time, fresh
    // thread per job); N>0 = persistent pool of N threads. Excess calls
    // queue FIFO. (Negative values behave as 0.)
    int workers = 0;
    double timeoutMs = 0;
    CancelTokenPtr cancel;
    std::function<void()> onStart, onTimeout, onAbort, onFinally;
    detail::ValueCallbackFn<T> onDone;
    std::function<void(const std::string&)> onError;
};

// Run `work` off the loop thread, bounded by `workers` (see field comment):
// the ephemeral lane runs one job at a time on a short-lived thread and the
// persistent pool never exceeds N threads; excess calls queue FIFO in both
// lanes. The timeout clock starts at submission (queue waiting counts); a
// job cancelled while queued NEVER executes (execution-begin claim at
// dequeue). Once executing, timeout/abort reject immediately and the work
// runs to completion with its result discarded (never kills a thread).
// `onStart` fires when execution actually begins, on the loop thread.
// Exactly-once settle via TerminalGuard; completions post to the loop.
template <typename T>
Promise<T> runBlocking(std::function<T()> work, BlockingOptions<T> options) {
    detail::ensureMainLoopPoster();

    struct State {
        Promise<T> promise = Promise<T>::pending();
        BlockingOptions<T> options;
        CancelTokenPtr linked;
        std::shared_ptr<detail::TerminalGuard> guard =
            std::make_shared<detail::TerminalGuard>();
        EventLoop::TimerId timerId = 0;
        bool timerArmed = false;
        bool retained = false;
        bool onStartFired = false;  // loop thread only
    };
    auto state = std::make_shared<State>();
    state->options = std::move(options);

    if (state->options.cancel && state->options.cancel->isCancelled()) {
        const CancelKind kind = state->options.cancel->kind();
        const std::string msg = detail::cancelMessage(
            kind, state->options.cancel->reason(), state->options.timeoutMs);
        if (kind == CancelKind::Timeout) {
            detail::invokeQuietly(state->options.onTimeout);
        } else {
            detail::invokeQuietly(state->options.onAbort);
        }
        detail::invokeQuietly(state->options.onFinally);
        return Promise<T>::reject(Thrown::make(std::move(msg)));
    }

    // Fires options.onStart at most once, on the loop thread, and always
    // before any terminal callback. Execution-begin (worker thread) posts
    // it via postToMainLoop; a racing loop-thread terminal settle fires it
    // inline first. Ordering assumption: postToMainLoop is FIFO per queue
    // and every firing path is serialized on the loop thread guarded by
    // onStartFired, so onStart can never run after onFinally. Queued-
    // cancelled jobs (execution never began) fire no onStart at all.
    auto fireOnStartOnce = [state] {
        if (!state->onStartFired) {
            state->onStartFired = true;
            detail::invokeQuietly(state->options.onStart);
        }
    };

    auto settleErrorClaimed = [state, fireOnStartOnce](const std::string& msg,
                                                       CancelKind kind) {
        if (state->timerArmed) {
            currentLoop().cancelTimer(state->timerId);
            state->timerArmed = false;
        }
        if (state->linked) state->linked->clearHandler();
        if (state->guard->hasStarted()) fireOnStartOnce();
        if (kind == CancelKind::Timeout) {
            detail::invokeQuietly(state->options.onTimeout);
        } else if (kind == CancelKind::Abort) {
            detail::invokeQuietly(state->options.onAbort);
        } else {
            detail::invokeQuietlyErr(state->options.onError, msg);
        }
        detail::invokeQuietly(state->options.onFinally);
        if (state->retained) {
            currentLoop().releaseExternal();
            state->retained = false;
        }
        state->promise.rejectWith(Thrown::make(msg));
    };
    auto settleErrorOnLoop = [state, settleErrorClaimed](const std::string& msg,
                                                          CancelKind kind) {
        if (!state->guard->tryClaim()) return;
        settleErrorClaimed(msg, kind);
    };

    if (state->options.cancel || state->options.timeoutMs > 0) {
        state->linked = detail::makeLinkedToken(
            state->options.cancel, state->options.timeoutMs, state->timerId,
            state->timerArmed,
            [state, settleErrorOnLoop](CancelKind kind, const std::string& reason) {
                settleErrorOnLoop(
                    detail::cancelMessage(kind, reason, state->options.timeoutMs),
                    kind);
            });
    }

    currentLoop().retainExternal();
    state->retained = true;
    // No onStart here: it fires at execution-begin (below), which for a
    // queued job may be much later - or never, if cancelled while queued.

    using Stored = std::conditional_t<std::is_void_v<T>, bool, std::optional<T>>;
    auto job = [state, fireOnStartOnce, work = std::move(work)]() mutable {
        // Execution-begin claim (worker thread, at dequeue): if the
        // terminal already claimed while queued, skip entirely - the work
        // must never run and no onStart fires.
        if (!state->guard->tryStart()) return;
        detail::postToMainLoop(fireOnStartOnce);
        Stored stored{};
        std::string error;
        bool ok = false;
        try {
            if constexpr (std::is_void_v<T>) {
                work();
                ok = true;
            } else {
                stored = work();
                ok = true;
            }
        } catch (const Thrown& e) {
            error = detail::thrownMessage(e);
        } catch (const std::exception& e) {
            error = e.what() && *e.what() ? std::string(e.what())
                                          : std::string("std/io: blocking work failed");
        } catch (...) {
            error = "std/io: blocking work failed";
        }
        // Timeout/abort may already have claimed the op on the loop thread;
        // the (still-running-to-completion) result is then discarded.
        if (!state->guard->tryClaim()) return;
        detail::postToMainLoop(
            [state, fireOnStartOnce, stored = std::move(stored),
             error = std::move(error), ok]() mutable {
                if (state->timerArmed) {
                    currentLoop().cancelTimer(state->timerId);
                    state->timerArmed = false;
                }
                if (state->linked) state->linked->clearHandler();
                fireOnStartOnce();
                if (ok) {
                    if constexpr (std::is_void_v<T>) {
                        detail::invokeQuietly(state->options.onDone);
                    } else {
                        detail::invokeQuietlyValue<T>(state->options.onDone, *stored);
                    }
                    detail::invokeQuietly(state->options.onFinally);
                    if (state->retained) {
                        currentLoop().releaseExternal();
                        state->retained = false;
                    }
                    if constexpr (std::is_void_v<T>) {
                        state->promise.fulfill();
                    } else {
                        state->promise.fulfill(std::move(*stored));
                    }
                } else {
                    detail::invokeQuietlyErr(state->options.onError, error);
                    detail::invokeQuietly(state->options.onFinally);
                    if (state->retained) {
                        currentLoop().releaseExternal();
                        state->retained = false;
                    }
                    state->promise.rejectWith(Thrown::make(error));
                }
            });
    };

    if (state->options.workers > 0) {
        detail::blockingEnsureSize(state->options.workers);
        detail::blockingSubmit(
            [job = std::move(job)]() mutable { job(); });
    } else {
        // Ephemeral lane: at most one job at a time (runtime.cpp dispatcher;
        // fresh thread when the lane activates, exits when it drains).
        // Never unbounded threads. The completion posts itself to the
        // loop; never join on the loop thread.
        detail::blockingSubmitEphemeral(
            [job = std::move(job)]() mutable { job(); });
    }
    return state->promise;
}

}  // namespace cp3::runtime::io
