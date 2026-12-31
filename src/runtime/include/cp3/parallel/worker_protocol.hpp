#pragma once

// An explicit Thread<P> uses three independent channels. Only the creator
// loop touches promises. Only the worker loop touches reply handles. The
// directions exchange copies (or proven fresh temporaries) with a request id.
#include "cp3/parallel/worker.hpp"
#include <unordered_map>

namespace cp3::runtime {

inline Thrown workerFailure(const char* message) {
    return Thrown::makeError(makeRef<::cp3::Error>(std::string(message)));
}

template<class Q, class R>
class WorkerRequest {
public:
    using Deliver = std::function<void(std::optional<R>, std::optional<Thrown>)>;
    Q data;

    WorkerRequest(Q in, Deliver send) : data(std::move(in)), send_(std::move(send)) {}
    WorkerRequest(const WorkerRequest&) = delete;
    WorkerRequest& operator=(const WorkerRequest&) = delete;

    bool settled() const noexcept { return !send_; }
    void respond(R value) { answer(clone(value), std::nullopt); }
    void reject(const Ref<::cp3::Error>& error) { reject(Thrown::makeError(error)); }
    void reject(const Thrown& error) { answer(std::nullopt, error.deepCopy()); }
    template<class T> void reject(const T& error) { reject(Thrown::make(error)); }

    // No strong reference to this object is kept by the request registry.
    // A queued request remains answerable until the last reference is gone.
    ~WorkerRequest() {
        if (!settled()) {
            try {
                if constexpr (std::is_constructible_v<R, Undefined>) respond(R(undefined));
                else if constexpr (std::is_constructible_v<R, std::nullopt_t>) respond(R(std::nullopt));
                else reject(workerFailure("Request was discarded without a response"));
            } catch (...) {
                // Exceptions cannot propagate from a destructor. Shutdown
                // still rejects any outstanding request on the creator loop.
            }
        }
    }
private:
    Deliver send_;
    void answer(std::optional<R> value, std::optional<Thrown> error) {
        if (!send_) throw workerFailure("Request already settled");
        auto deliver = std::exchange(send_, {});
        deliver(std::move(value), std::move(error));
    }
};

namespace worker_detail {

template<class T> using Slot = std::conditional_t<std::is_void_v<T>, Undefined, T>;

template<class In, class Out, class Q, class R, class C>
struct ProtocolState : std::enable_shared_from_this<ProtocolState<In, Out, Q, R, C>> {
    using Request = WorkerRequest<Slot<Q>, Slot<R>>;
    using Reply = Promise<Slot<R>>;
    using ErrorFn = std::function<void(const Thrown&)>;
    // Creator-side state
    EventLoop& owner = currentLoop();
    std::thread thread;
    std::uint64_t nextId = 1;
    std::unordered_map<std::uint64_t, Reply> requests;
    std::vector<std::function<void(Slot<Out>)>> messages;
    std::vector<ErrorFn> errors;
    std::vector<std::function<void(double)>> exits;
    std::optional<Promise<void>> ready;
    std::optional<Promise<C>> closing;
    Promise<void> terminated;
    bool exited = false, initialized = false;
    std::optional<Thrown> startupError;

    // Bound only during the target loop's lifetime. All posts share a FIFO.
    std::mutex mutex;
    EventLoop* target = nullptr;
    std::deque<Task> backlog;
    bool ended = false;
    std::atomic<bool> stopping{false};
    std::atomic<bool> forced{false};

    // Worker-side state
    std::vector<std::function<void(Slot<In>)>> listeners;
    std::function<void(Ref<Request>)> handler;
    std::function<void()> cleanup;
    std::optional<Slot<C>> result;
    std::optional<Thrown> failure;

    bool enqueue(Task task) {
        std::lock_guard lock(mutex);
        if (ended) return false;
        if (target) target->postFromThread(std::move(task));
        else backlog.emplace_back(std::move(task));
        return true;
    }

    void error(Thrown reason) {
        owner.postFromThread([self = this->shared_from_this(), reason = reason.deepCopy()] {
            for (auto& fn : self->errors) fn(reason);
        });
    }

    void shutdown(bool force) {
        if (exited) return;
        if (force) {
            forced = true;
            stopping = true;
            std::lock_guard lock(mutex);
            if (target) target->stop();
        } else if (!stopping.exchange(true)) {
            enqueue([this] {
                try {
                    if (cleanup && !forced) cleanup();
                    else currentLoop().stop();
                } catch (...) {
                    failure = Thrown::fromCurrentException().deepCopy();
                    currentLoop().stop();
                }
            });
        }
    }

    void finish() {
        // This turn is posted only after the worker loop and all subsystem
        // teardown hooks have finished. No owner work is needed by the thread.
        if (thread.joinable()) thread.join();
        exited = true;
        owner.releaseExternal();
        auto reason = failure.value_or(workerFailure("Worker has stopped"));
        if (!initialized) {
            startupError = reason;
            if (ready) ready->rejectWith(reason);
        }
        for (auto& [id, promise] : requests) promise.rejectWith(reason);
        requests.clear();
        if (closing) {
            if (failure || forced) closing->rejectWith(reason);
            else if constexpr (std::is_void_v<C>) closing->fulfill();
            else if (result) closing->fulfill(std::move(*result));
            else closing->rejectWith(workerFailure("Missing worker close result"));
        }
        terminated.fulfill();
        if (failure) for (auto& fn : errors) fn(*failure);
        for (auto& fn : exits) fn(failure ? 1.0 : 0.0);
        messages.clear();
        errors.clear();
        exits.clear();
    }

    template<class Entry>
    void run(Entry entry) {
        auto& loop = currentLoop();
        detail::WorkerCleanup teardown;
        detail::workerCleanup = &teardown;
        loop.retainExternal();
        try {
            if (!forced) {
                entry();
                owner.postFromThread([self = this->shared_from_this()] {
                    self->initialized = true;
                    if (self->ready) self->ready->fulfill();
                });
                {
                    std::lock_guard lock(mutex);
                    target = &loop;
                    for (auto& event : backlog) loop.postFromThread(std::move(event));
                    backlog.clear();
                }
                if (!forced) loop.run();
            }
        } catch (...) {
            failure = Thrown::fromCurrentException().deepCopy();
        }
        {
            std::lock_guard lock(mutex);
            ended = true;
            target = nullptr;
            backlog.clear();
        }
        for (auto& release : *std::exchange(detail::workerCleanup, nullptr)) {
            try { release(); } catch (...) { failure = Thrown::fromCurrentException().deepCopy(); }
        }
        listeners.clear();
        handler = nullptr;
        cleanup = nullptr;
        loop.releaseExternal();
        owner.postFromThread([self = this->shared_from_this()] { self->finish(); });
    }

    void receive(std::uint64_t id, Slot<Q> value) {
        if (stopping) return;
        auto request = makeRef<Request>(std::move(value),
            [weak = this->weak_from_this(), id](std::optional<Slot<R>> data, std::optional<Thrown> error) {
                if (auto self = weak.lock()) {
                    // A retained alias can also die during worker teardown.
                    std::lock_guard lock(self->mutex);
                    if (self->ended) return;
                    self->owner.postFromThread([self, id, data = std::move(data), error = std::move(error)]() mutable {
                        auto slot = self->requests.extract(id);
                        if (slot.empty()) return;
                        if (error) slot.mapped().rejectWith(*error);
                        else slot.mapped().fulfill(std::move(*data));
                    });
                }
            });
        try {
            if (!handler) throw workerFailure("Worker has no request handler");
            handler(request);
        } catch (...) {
            if (request->settled()) error(Thrown::fromCurrentException());
            else request->reject(Thrown::fromCurrentException());
        }
    }
};
}  // namespace worker_detail

template<class In, class Out, class Q, class R, class C>
class ProtocolThread {
    using State = worker_detail::ProtocolState<In, Out, Q, R, C>;
    using Request = typename State::Request;
    State* state_;
public:
    explicit ProtocolThread(State* state) : state_(state) {}

    template<class F> void onMessage(F f) {
        state_->listeners.emplace_back(std::move(f));
    }
    template<class T> void postMessage(const T& value) { postMessageFresh(clone(value)); }
    template<class T> void postMessageFresh(T value) {
        static_assert(detail::stealable_payload_v<T>);
        state_->owner.postFromThread([s = state_->shared_from_this(), value = std::move(value)] {
            if (s->stopping) return;
            for (auto& fn : s->messages) fn(value);
        });
    }
    template<class F> void onRequest(F f) {
        if (state_->handler) throw workerFailure("Only one onRequest handler is allowed");
        state_->handler = [f = std::move(f), s = state_](Ref<Request> request) mutable {
            if constexpr (std::is_void_v<decltype(f(request))>) {
                f(request);
            } else {
                auto promise = f(request);
                promise.then([request] {}, [request, s](const Thrown& error) {
                    if (request->settled()) s->error(error);
                    else request->reject(error);
                });
            }
        };
    }
    template<class F> void onClose(F f) {
        if (state_->cleanup) throw workerFailure("Only one onClose handler is allowed");
        state_->cleanup = [s = state_, f = std::move(f)]() mutable {
            auto complete = [s](const auto&... value) {
                if constexpr (!std::is_void_v<C>) s->result.emplace(clone(value)...);
                currentLoop().stop();
            };
            if constexpr (detail::is_promise_v<decltype(f())>) {
                f().then(complete, [s](const Thrown& error) {
                    s->failure = error.deepCopy();
                    currentLoop().stop();
                });
            } else if constexpr (std::is_void_v<C>) {
                f();
                complete();
            } else complete(f());
        };
    }
};

template<class In, class Out, class Q, class R, class C>
class ProtocolWorker {
    using State = worker_detail::ProtocolState<In, Out, Q, R, C>;
    std::shared_ptr<State> s_;
public:
    explicit ProtocolWorker(std::shared_ptr<State> s) : s_(std::move(s)) {}
    ProtocolWorker(ProtocolWorker&&) noexcept = default;
    ~ProtocolWorker() {
        if (s_ && !s_->stopping && !s_->exited) s_->shutdown(true);
    }
    template<class F> void onMessage(F f) { s_->messages.emplace_back(std::move(f)); }
    template<class F> void onError(F f) { s_->errors.emplace_back(std::move(f)); }
    template<class F> void onExit(F f) { s_->exits.emplace_back(std::move(f)); }
    Promise<void> ready() {
        if (s_->initialized) return Promise<void>::resolve();
        if (s_->startupError) return Promise<void>::reject(*s_->startupError);
        if (!s_->ready) s_->ready.emplace();
        return *s_->ready;
    }
    template<class T> void postMessage(const T& value) { postMessageFresh(clone(value)); }
    template<class T> void postMessageFresh(T value) {
        static_assert(detail::stealable_payload_v<T>);
        if (s_->stopping || !s_->enqueue([s = s_.get(), value = std::move(value)] {
            if (s->stopping) return;
            for (auto& f : s->listeners) {
                try { f(value); } catch (...) { s->error(Thrown::fromCurrentException()); }
            }
        })) throw workerFailure("Cannot send to a stopped worker");
    }
    template<class T> auto request(const T& value) { return requestFresh(clone(value)); }
    template<class T> auto requestFresh(T value) {
        static_assert(detail::stealable_payload_v<T>);
        typename State::Reply promise;
        const auto id = s_->nextId++;
        s_->requests.emplace(id, promise);
        if (s_->stopping || !s_->enqueue([s = s_.get(), id, value = std::move(value)]() mutable {
            s->receive(id, std::move(value));
        })) {
            s_->requests.erase(id);
            promise.rejectWith(workerFailure("Cannot request from a stopped worker"));
        }
        return promise;
    }
    Promise<C> close() {
        if (!s_->closing) {
            if (s_->exited || s_->forced) return Promise<C>::reject(workerFailure("Worker has stopped"));
            if (!s_->requests.empty()) return Promise<C>::reject(workerFailure("Await outstanding worker requests before close()"));
            s_->closing.emplace();
            s_->shutdown(false);
        }
        return *s_->closing;
    }
    Promise<void> terminate() {
        s_->shutdown(true);
        return s_->terminated;
    }
};

template<class In, class Out, class Q, class R, class C>
auto startProtocolWorker(void (*entry)(ProtocolThread<In, Out, Q, R, C>&)) {
    auto s = std::make_shared<worker_detail::ProtocolState<In, Out, Q, R, C>>();
    s->owner.retainExternal();
    try {
        s->thread = std::thread([s, entry] {
            ProtocolThread<In, Out, Q, R, C> thread(s.get());
            s->run([&] { entry(thread); });
        });
    } catch (...) {
        s->owner.releaseExternal();
        throw;
    }
    return ProtocolWorker<In, Out, Q, R, C>(std::move(s));
}

}  // namespace cp3::runtime
