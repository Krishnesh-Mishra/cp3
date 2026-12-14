// =============================================================================
// cp3/parallel/worker_channel.hpp - one direction of a worker's typed channel.
//
// OWNERSHIP: runtime module. Part of the generated-code ABI (included by
// cp3/parallel/worker.hpp; codegen includes only the latter).
//
// `ChannelPort<P>` is the mailbox + listener registry of one direction and
// `WorkerChannel<In, Out>` owns both directions. The worker handles in
// worker.hpp are thin facades over these; keeping the channel here lets the
// public header stay within the header budget (STYLE.md sec.2).
// =============================================================================
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "cp3/async/eventloop.hpp"
#include "cp3/async/promise.hpp"
#include "cp3/core/error.hpp"
#include "cp3/core/runtime.hpp"
#include "cp3/core/value.hpp"
// Rigtorp SPSCQueue 2.0.1, MIT, commit cd49c7cb430fbb298d981c1793c0d46348c4c9d5.
#include "cp3/third_party/SPSCQueue.h"

namespace cp3::runtime {

// Forward declarations for the cycle-collector handles (cp3/core/cycle.hpp,
// included by generated code that spells them): named here so the move-steal
// trait in `detail` can specialise on them whether or not this header's
// includer pulled cycle.hpp in first.
template <class T>
class CycleRef;
template <class T>
class CycleWeakRef;

namespace detail {

// A stand-in slot for a `void` channel direction (never carries a value).
struct VoidSlot {};

template <class P>
struct PortSlot {
    using type = P;
};

template <>
struct PortSlot<void> {
    using type = VoidSlot;
};

template <class P>
using port_slot_t = typename PortSlot<P>::type;

// A void direction has a nullary listener. `std::conditional_t` cannot spell
// this: both branches are formed eagerly, and `std::function<void(const void&)>`
// is ill-formed even when the void branch would be selected.
template <class P>
struct PortListener {
    using type = std::function<void(const P&)>;
};

template <>
struct PortListener<void> {
    using type = std::function<void()>;
};

template <class P>
using port_listener_t = typename PortListener<P>::type;

// ---------------------------------------------------------------------------
// Move-steal backstop for `ChannelPort::sendFresh` (below).
//
// Codegen emits the move-steal send only for provably-fresh whole-graph
// temporaries and runs its own field walk first; this trait is the
// fail-closed backstop: a payload type that is thread-confined or a link
// structured clone deliberately severs is a compile error at the send site
// rather than a silent cross-thread steal. It sees only the payload type
// itself, so it covers the wrapper/container spellings below and cannot
// introspect fields of a generated struct/class held through `Ref<T>`
// (std::shared_ptr) - that part of the graph is codegen's gate to prove.
// ---------------------------------------------------------------------------
template <class T>
struct StealablePayload : std::true_type {};
// A weak link must not smuggle a shared object across the thread boundary:
// `clone` severs it on purpose (value.hpp's Cloner<WeakRef>), and a stolen
// weak link would keep pointing at sender-side state.
template <class T>
struct StealablePayload<WeakRef<T>> : std::false_type {};
template <class T>
struct StealablePayload<CycleWeakRef<T>> : std::false_type {};
// Plain (non-atomic) owner counts: the handle must never cross threads,
// pooled control blocks included.
template <class T>
struct StealablePayload<LocalRef<T>> : std::false_type {};
template <class T>
struct StealablePayload<CycleRef<T>> : std::false_type {};
// A shared closure cell: `clone` makes an independent cell for isolation;
// stealing would share the box between threads.
template <class T>
struct StealablePayload<Cell<T>> : std::false_type {};
template <class E, class A>
struct StealablePayload<std::vector<E, A>> : StealablePayload<E> {};
template <class E>
struct StealablePayload<std::optional<E>> : StealablePayload<E> {};
template <class E>
struct StealablePayload<::cp3::runtime::OptionalHandle<E>>
    : StealablePayload<E> {};
template <class... Ts>
struct StealablePayload<std::variant<Ts...>>
    : std::bool_constant<(StealablePayload<Ts>::value && ...)> {};

template <class T>
inline constexpr bool stealable_payload_v =
    StealablePayload<std::remove_cv_t<std::remove_reference_t<T>>>::value;

}  // namespace detail
// ---------------------------------------------------------------------------
// ChannelPort<P> - one direction of a worker's typed channel.
//
// A port is both a mailbox and a listener registry. Sending is thread-safe
// (that is the whole point: the other end lives on another OS thread); inbound
// traffic is drained on the `EventLoop` the port is bound to, so listeners run
// on their own thread's loop, never on the sender's.
//
// Queue-until-listener: an event with no listener is left in the queue; the
// next attach re-pokes the loop and delivers it. Message events are FIFO; an
// error event never overtakes an older message that has a listener (or vice
// versa) because both share one sequence counter.
// ---------------------------------------------------------------------------
template <class P>
class ChannelPort {
public:
    using Slot = detail::port_slot_t<P>;
    using MessageListener = detail::port_listener_t<P>;
    using ErrorListener = std::function<void(const Thrown&)>;
    using RequestPromise =
        std::conditional_t<std::is_void_v<P>, Promise<void>, Promise<P>>;

    ChannelPort() = default;
    ChannelPort(const ChannelPort&) = delete;
    ChannelPort& operator=(const ChannelPort&) = delete;

    // What to do with an error thrown by one of this port's listeners: report
    // it as an `"error"` event on the opposite direction of the channel
    // (`thread.on("error")` / `w.on("error")`), per D80. The peer port carries a
    // different payload type, so the wiring is type-erased here.
    void setErrorSink(std::function<void(const Thrown&)> sink) {
        errorSink_ = std::move(sink);
    }

    // Bind the loop that services inbound traffic. Posts one drain turn so
    // everything queued before the bind is delivered promptly, and so a queue
    // that filled while no loop was bound cannot stall.
    void bind(EventLoop& loop) {
        loop_.store(&loop, std::memory_order_release);
        poke();
    }

    void onMessage(MessageListener listener) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) {
                return;
            }
            // Copy-on-write publish: registration (rare) pays one vector
            // copy so `drain` can snapshot by copying a `shared_ptr`
            // instead of allocating + copying the listener vector (and
            // every `std::function` in it) for EVERY delivered message.
            // A listener attached during an in-flight delivery lands in
            // the next snapshot only - exactly as the old per-message
            // vector copy behaved.
            auto next =
                std::make_shared<std::vector<MessageListener>>(*messageListeners_);
            next->push_back(std::move(listener));
            messageListeners_ = std::move(next);
        }
        poke();
    }

    void onError(ErrorListener listener) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) {
                return;
            }
            auto next =
                std::make_shared<std::vector<ErrorListener>>(*errorListeners_);
            next->push_back(std::move(listener));
            errorListeners_ = std::move(next);
        }
        poke();
    }

    // Queue a `request(v)` answer slot. The next message event fulfils the
    // oldest slot instead of reaching the message listeners.
    void addRequest(RequestPromise promise) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) {
                return;  // `terminate()` already ran: the request is dropped
            }
            requests_.push_back(std::move(promise));
        }
        poke();
    }

    // Send a value: deep copy now (the sender's thread), enqueue, wake the peer
    // loop. Never blocks.
    template <class U = P, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    void send(const U& value) {
        pushMessage(Slot(clone(value)));
    }

    // Send a provably-fresh value by move instead of by clone. Codegen emits
    // this only for whole-graph temporaries (literals and fresh constructions
    // whose sender side holds no reference besides the temporary itself), so
    // moving the payload into the queue slot preserves isolation: the sender
    // held only references into the fresh graph, the move nulls the
    // temporary's handles (shared_ptr/string/vector move semantics), and the
    // temporary's destruction afterwards frees nothing that was transferred.
    // The static_assert is the fail-closed backstop for payload types that
    // must never cross threads (see detail::StealablePayload).
    template <class U = P, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    void sendFresh(U&& value) {
        static_assert(detail::stealable_payload_v<U>,
                      "worker move-steal send: this payload type is "
                      "thread-confined (LocalRef/CycleRef) or a weak/cell "
                      "link that structured clone severs; use the cloning "
                      "send instead");
        pushMessage(Slot(std::move(value)));
    }

    // Send an error event (a handler's throw on the other side).
    void sendError(const Thrown& reason) {
        pushError(reason.deepCopy());
    }

    // Drop everything queued and stop accepting sends. `terminate()` uses this;
    // pending requests are dropped (left unsettled, not rejected - a rejection
    // nobody observes would trip D43).
    void close() {
        std::lock_guard<std::mutex> lock(mutex_);
        closed_ = true;
        while (messages_.front() != nullptr) messages_.pop();
        overflow_.reset();
        errors_.clear();
        requests_.clear();
    }

    bool closed() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return closed_;
    }

    // Deliver everything that has a consumer right now. Runs on the bound loop
    // thread (posted by `poke`), never on a sender's thread; listeners are
    // invoked outside the lock and a throwing one becomes an error event on the
    // sibling port - the throwing side keeps serving (D80).
    void drain() {
        // Clear the posted-drain flag BEFORE the first queue check below
        // (see `poke`): this ordering is what makes coalescing loss-free.
        // A sender that enqueues after this check must observe `false`
        // and post a fresh drain; a sender that observes `true` enqueued
        // before this drain's mutex-protected check and is seen by it.
        drainPosted_.store(false);
        for (;;) {
            bool isError = false;
            bool haveMessage = false;
            bool haveError = false;
            bool hasRequest = false;
            Slot value{};
            Thrown error;
            std::shared_ptr<const std::vector<MessageListener>> messageListeners;
            std::shared_ptr<const std::vector<ErrorListener>> errorListeners;
            RequestPromise request;

            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (closed_) {
                    return;
                }
                MessageEvent* const ringHead = messages_.front();
                MessageEvent* const message = ringHead != nullptr
                    ? ringHead
                    : (overflow_ && !overflow_->empty() ? &overflow_->front() : nullptr);
                haveMessage = message != nullptr &&
                              (!requests_.empty() || !messageListeners_->empty());
                haveError = !errors_.empty() && !errorListeners_->empty();
                if (!haveMessage && !haveError) {
                    return;  // nothing anyone can consume; wait for an attach
                }
                // Oldest event first, whichever queue it is in.
                isError = haveError &&
                          (!haveMessage ||
                           errors_.front().seq < message->seq);
                if (isError) {
                    error = std::move(errors_.front().reason);
                    errors_.pop_front();
                    errorListeners = errorListeners_;
                } else {
                    value = std::move(message->value);
                    if (ringHead != nullptr) {
                        messages_.pop();
                    } else {
                        overflow_->pop_front();
                    }
                    if (!requests_.empty()) {
                        request = std::move(requests_.front());
                        requests_.pop_front();
                        hasRequest = true;
                    } else {
                        messageListeners = messageListeners_;
                    }
                }
            }

            if (isError) {
                for (const ErrorListener& listener : *errorListeners) {
                    try {
                        listener(error);
                    } catch (...) {
                        // An error listener's own throw must not ping-pong; the
                        // loop keeps serving (D80: only message handlers report).
                    }
                }
                continue;
            }

            if (hasRequest) {
                try {
                    if constexpr (std::is_void_v<P>) {
                        request.fulfill();
                    } else {
                        // `value` is a drained local with no later read (the
                        // request branch continues below), so move it into the
                        // by-value `fulfill` parameter instead of copying it.
                        request.fulfill(std::move(value));
                    }
                } catch (...) {
                    reportHandlerThrow();
                }
                continue;
            }

            for (const MessageListener& listener : *messageListeners) {
                try {
                    invokeMessage(listener, value);
                } catch (...) {
                    reportHandlerThrow();
                }
            }
        }
    }

private:
    struct MessageEvent {
        std::uint64_t seq;
        Slot value;

        MessageEvent(std::uint64_t sequence, Slot&& payload)
            noexcept(std::is_nothrow_move_constructible_v<Slot>)
            : seq(sequence), value(std::move(payload)) {}
    };

    struct ErrorEvent {
        std::uint64_t seq = 0;
        Thrown reason;
    };

    static void invokeMessage(const MessageListener& listener, const Slot& value) {
        if constexpr (std::is_void_v<P>) {
            (void)value;
            listener();
        } else {
            listener(value);
        }
    }

    void pushMessage(Slot value) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) {
                return;
            }
            const std::uint64_t sequence = nextSeq_++;
            // The mutex serializes queue access and shares ordering with errors.
            // A full ring spills without letting later messages pass the spill.
            if ((overflow_ && !overflow_->empty()) ||
                !messages_.try_emplace(sequence, std::move(value))) {
                if (!overflow_) overflow_.emplace();
                overflow_->emplace_back(sequence, std::move(value));
            }
        }
        poke();
    }

    void pushError(Thrown reason) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) {
                return;
            }
            errors_.push_back(ErrorEvent{nextSeq_++, std::move(reason)});
        }
        poke();
    }

    // Turn a listener's C++ exception into an error event on the sibling port.
    void reportHandlerThrow() {
        if (errorSink_) {
            errorSink_(Thrown::fromCurrentException());
        }
    }

    // Nudge the bound loop to run a drain turn. Safe from any thread.
    // Coalesced: at most one drain task is queued-or-running at a time, so
    // a burst of sends costs one event-loop task enqueue, not one per
    // message. `loop_` is atomic (written once by `bind`, before the peer
    // thread exists or on that thread itself), which also drops the old
    // second mutex acquisition every send paid just to re-read it after
    // `pushMessage` had already locked. `drainPosted_` uses the default
    // seq_cst operations: with `drain` clearing the flag before its first
    // mutex-protected queue check, a poke that observes `true` has
    // enqueued (under `mutex_`) before that check, and a poke that
    // observes `false` posts a new drain the running drain cannot miss.
    void poke() {
        EventLoop* loop = loop_.load(std::memory_order_acquire);
        if (loop == nullptr) {
            return;
        }
        if (drainPosted_.exchange(true)) {
            return;  // a drain is already queued or running; it will see us
        }
        try {
            loop->postFromThread([this]() { drain(); });
        } catch (...) {
            drainPosted_.store(false);
            throw;
        }
    }

    mutable std::mutex mutex_;
    // Written once by `bind` (main side before the worker thread spawns,
    // worker side on the worker thread before its entry runs) and read by
    // `poke` from the sending thread; atomic so that read needs no lock.
    std::atomic<EventLoop*> loop_{nullptr};
    std::atomic<bool> drainPosted_{false};
    std::function<void(const Thrown&)> errorSink_;
    bool closed_ = false;
    std::uint64_t nextSeq_ = 0;
    // 64-deep SPSC ring for slots up to 64 bytes (ring storage stays
    // <= ~4 KiB per port): bursts beyond the old 16-deep ring no longer
    // spill into the allocating `std::deque` overflow path. Larger slots
    // keep the shallow ring - their deque spill is already amortized by
    // the payload copies that dominate. FIFO ordering is unchanged: the
    // mutex serializes producers against the `overflow_` non-empty check,
    // so a spilled message can never be overtaken by a later ring entry.
    static constexpr std::size_t kRingCapacity =
        sizeof(MessageEvent) <= 64 ? 64 : 16;
    rigtorp::SPSCQueue<MessageEvent> messages_{kRingCapacity};
    std::optional<std::deque<MessageEvent>> overflow_;
    std::deque<ErrorEvent> errors_;
    // Immutable listener snapshots, copy-on-write published under `mutex_`
    // (see `onMessage`); `drain` copies the `shared_ptr` under the lock
    // and invokes outside it, with no per-message vector allocation/copy.
    std::shared_ptr<const std::vector<MessageListener>> messageListeners_ =
        std::make_shared<std::vector<MessageListener>>();
    std::shared_ptr<const std::vector<ErrorListener>> errorListeners_ =
        std::make_shared<std::vector<ErrorListener>>();
    std::deque<RequestPromise> requests_;
};

// ---------------------------------------------------------------------------
// WorkerChannel<In, Out> - the two directions of one worker's channel.
// ---------------------------------------------------------------------------
template <class In, class Out>
class WorkerChannel {
public:
    WorkerChannel() {
        toWorker_.setErrorSink([this](const Thrown& reason) { toMain_.sendError(reason); });
        toMain_.setErrorSink([this](const Thrown& reason) { toWorker_.sendError(reason); });
    }

    WorkerChannel(const WorkerChannel&) = delete;
    WorkerChannel& operator=(const WorkerChannel&) = delete;

    ChannelPort<In>& toWorker() { return toWorker_; }
    ChannelPort<Out>& toMain() { return toMain_; }

    // Main-thread side of the wiring (done before the thread starts).
    void bindMain(EventLoop& loop) { toMain_.bind(loop); }

    // Worker-thread startup. Retains the worker's own loop as an external
    // producer so `run()` stays alive (and never exits) while messages can
    // still arrive. Returns false when `terminate()` already ran: the thread
    // must exit without running the entry or the loop.
    bool bindWorker(EventLoop& loop) {
        toWorker_.bind(loop);
        std::lock_guard<std::mutex> lock(stateMutex_);
        workerLoop_ = &loop;
        if (stopRequested_) {
            return false;
        }
        loop.retainExternal();
        workerLoopRetained_ = true;
        return true;
    }

    // Worker-thread exit: hand back the loop retain if it still holds one.
    void workerExiting() noexcept {
        EventLoop* loop = nullptr;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            if (workerLoopRetained_) {
                loop = workerLoop_;
                workerLoopRetained_ = false;
            }
        }
        if (loop != nullptr) {
            loop->releaseExternal();
        }
    }

    // `w.terminate()`: stop the worker loop, drop queued traffic and pending
    // requests. Idempotent; returns true only for the first call.
    bool requestStop() {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (stopRequested_) {
            return false;
        }
        stopRequested_ = true;
        if (workerLoopRetained_) {
            workerLoopRetained_ = false;
            workerLoop_->releaseExternal();
            workerLoop_->stop();
        }
        toWorker_.close();
        toMain_.close();
        return true;
    }

private:
    mutable std::mutex stateMutex_;
    EventLoop* workerLoop_ = nullptr;
    bool workerLoopRetained_ = false;
    bool stopRequested_ = false;
    ChannelPort<In> toWorker_;
    ChannelPort<Out> toMain_;
};

}  // namespace cp3::runtime
