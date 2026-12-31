#pragma once

// The submitting event loop alone owns the queue, capacity, counters and
// promises. A worker owns its callbacks and module state. Only the port's loop
// pointer needs a lock, so retiring a worker cannot race a cross-thread post.
#include "cp3/parallel/worker.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <map>
#include <mutex>
#include <optional>

namespace cp3::runtime {

struct PoolOptions {
    std::optional<double> min, max, idleTimeout, shrinkBy;
    bool roundRobin = false;
    bool autoRestart = false;
};

struct PoolInfo {
    std::string state = "new";
    double size{}, active{}, idle{}, pending{}, starting{}, stopping{};
    double min{}, max{}, completed{}, failed{}, restarts{};
};

namespace pool_detail {

inline Thrown error(const char* text) { return Thrown::make(std::string(text)); }

struct Policy {
    unsigned low = 1;
    unsigned high = std::max(1u, std::thread::hardware_concurrency());
    unsigned step = 1;
    double interval = 30000;

    static unsigned count(double n, const char* message) {
        if (!std::isfinite(n) || n < 0 || n > UINT32_MAX || std::floor(n) != n)
            throw error(message);
        return static_cast<unsigned>(n);
    }
    void update(const PoolOptions& options) {
        auto next = *this;
        if (options.min) next.low = count(*options.min, "size.min must be a nonnegative integer");
        if (options.max) next.high = count(*options.max, "size.max must be a positive integer");
        if (options.shrinkBy) next.step = count(*options.shrinkBy, "shrinkBy must be a positive integer");
        if (options.idleTimeout) next.interval = *options.idleTimeout;
        if (next.low > next.high || !next.high || !next.step ||
            !std::isfinite(next.interval) || next.interval <= 0)
            throw error("WorkerPool needs min <= max, positive max, shrinkBy and idleTimeout");
        *this = next;
    }
};

template<class T> using Slot = std::conditional_t<std::is_void_v<T>, Undefined, T>;

template<class R, class F, class... Args>
Promise<R> invoke(F& callback, Args&&... args) {
    using Ret = std::invoke_result_t<F&, Args...>;
    if constexpr (std::is_same_v<Ret, Promise<R>>) {
        return callback(std::forward<Args>(args)...);
    } else if constexpr (std::is_void_v<R>) {
        callback(std::forward<Args>(args)...);
        return Promise<void>::resolve();
    } else {
        return Promise<R>::resolve(callback(std::forward<Args>(args)...));
    }
}

// Do not invoke a coroutine through a temporary lambda. Its closure and its
// captures live in the worker's handler table until the loop stops.
template<class In, class Out, class Q, class R, class C>
struct Handlers {
    std::function<Promise<R>(Q)> task;
    std::function<Promise<void>(Slot<In>)> broadcast;
    std::function<Promise<C>()> close;
    std::function<void(Slot<Out>)> publish;
};

template<class E, class C>
struct Event {
    double id{};
    Slot<E> data{};
    Slot<C> result{};
    double code{};
    double attempt{};
    std::string reason;
    Thrown error;
};

} // namespace pool_detail

template<class In, class Out, class Q, class R, class C>
class PoolThread {
    using H = pool_detail::Handlers<In, Out, Q, R, C>;
    H* handlers_;
public:
    const double id;
    PoolThread(H& handlers, unsigned index) : handlers_(&handlers), id(index) {}

    template<class F> void onTask(F fn) const {
        if (handlers_->task) throw pool_detail::error("PoolThread supports one onTask handler");
        handlers_->task = [fn = std::move(fn)](Q task) mutable {
            return pool_detail::invoke<R>(fn, std::move(task));
        };
    }
    template<class F> void on(F fn) const {
        if (handlers_->broadcast) throw pool_detail::error("PoolThread supports one broadcast handler");
        handlers_->broadcast = [fn = std::move(fn)](pool_detail::Slot<In> message) mutable {
            return pool_detail::invoke<void>(fn, std::move(message));
        };
    }
    template<class F> void onClose(F fn) const {
        if (handlers_->close) throw pool_detail::error("PoolThread supports one onClose handler");
        handlers_->close = [fn = std::move(fn)]() mutable {
            return pool_detail::invoke<C>(fn);
        };
    }
    void emit(const pool_detail::Slot<Out>& data) const { handlers_->publish(clone(data)); }
};

namespace pool_detail {

template<class In, class Out, class Q, class R, class C>
class State final : public std::enable_shared_from_this<State<In,Out,Q,R,C>> {
    using Thread = PoolThread<In,Out,Q,R,C>;
    using H = Handlers<In,Out,Q,R,C>;
    using Notice = Event<Out,C>;
    using Close = std::conditional_t<std::is_void_v<C>, void, Array<Slot<C>>>;
    using Clock = std::chrono::steady_clock;
    enum class Phase { Starting, Idle, Running, Stopping };

    struct Worker {
        explicit Worker(unsigned index) : id(index) {}
        unsigned id;
        Phase phase = Phase::Starting;
        Clock::time_point idleSince{};
        unsigned attempts{};
        std::optional<Thrown> previous;
        std::string previousReason;
        std::optional<Promise<R>> job;
        std::deque<std::pair<std::uint64_t,Slot<In>>> messages;
        std::string reason;
        std::uint64_t assigned{};

        // The fields above are accessed only on the owner loop. The lock
        // protects publication/disconnection of this worker's event loop.
        std::mutex mutex;
        EventLoop* loop{};
        bool stopRequested{};
        void stop() {
            std::lock_guard lock(mutex);
            stopRequested = true;
            if (loop) loop->stop();
        }
        void post(Task fn) {
            std::lock_guard lock(mutex);
            if (loop && !stopRequested) loop->postFromThread(std::move(fn));
        }

        // Accessed on the worker loop only, then collected after join.
        H handlers;
        Slot<C> summary{};
        std::optional<Thrown> failure;
        std::thread native;
    };
    using W = std::shared_ptr<Worker>;
    struct Job { Q task; Promise<R> reply; std::uint64_t sequence; };
    struct Warm { unsigned target; Promise<void> done; };

    EventLoop& owner_ = currentLoop();
    std::function<Promise<void>(Thread&)> entry_;
    std::map<unsigned, W> workers_;
    std::deque<Job> jobs_;
    std::vector<Warm> warm_;
    std::vector<Promise<void>> waits_;
    std::map<unsigned, Slot<C>> summaries_;
    std::map<std::string,std::vector<std::function<void(Notice)>>> listeners_;
    std::optional<Promise<Close>> close_;
    std::optional<Promise<void>> terminate_;
    std::optional<Thrown> closeFailure_;
    // A failed slot must stay unavailable after exhausting its retry budget.
    // Otherwise the normal refill pass can start that same slot indefinitely.
    std::map<unsigned,Thrown> failedSlots_;
    std::optional<unsigned> startupLimit_;
    std::uint64_t sequence_{};
    PoolInfo counters_;
    Policy policy_;
    unsigned cursor_{};
    bool roundRobin_, autoRestart_, initialized_{};
    std::optional<TimerHandle> timer_;
    std::optional<Clock::time_point> lastRetirement_;
    bool pumping_{}, repump_{};

    bool closing() const { return close_.has_value() || terminate_.has_value(); }
    static Thrown closedError() { return error("WorkerPool is closing or closed"); }
    static constexpr unsigned restartLimit = 3;

    unsigned capacity() const {
        const auto usable = policy_.high - static_cast<unsigned>(std::count_if(
            failedSlots_.begin(), failedSlots_.end(),
            [this](const auto& item) { return item.first < policy_.high; }));
        return std::min(usable, startupLimit_.value_or(usable));
    }

    void notify(const std::string& name, const Notice& notice) {
        auto found = listeners_.find(name);
        if (found == listeners_.end()) return;
        auto copy = found->second;
        for (auto& callback : copy) callback(notice);
    }

    void start(unsigned id, unsigned attempts = 0, std::optional<Thrown> previous = {},
               std::string reason = {}) {
        auto w = std::make_shared<Worker>(id);
        w->attempts = attempts;
        w->previous = std::move(previous);
        w->previousReason = std::move(reason);
        workers_.emplace(id, w);
        owner_.retainExternal();
        try {
            w->native = std::thread([self = this->shared_from_this(), w] {
                self->serve(w);
                self->owner_.postFromThread([self,w] { self->exited(w); });
            });
        } catch (...) {
            owner_.releaseExternal();
            workers_.erase(id);
            throw;
        }
    }

    void serve(const W& w) {
        EventLoop& loop = currentLoop();
        {
            std::lock_guard lock(w->mutex);
            if (w->stopRequested) return;
            w->loop = &loop;
        }
        detail::WorkerCleanup cleanup;
        detail::workerCleanup = &cleanup;
        loop.retainExternal();
        Thread thread(w->handlers, w->id);
        auto self = this->shared_from_this();
        w->handlers.publish = [self,w](Slot<Out> data) {
            self->owner_.postFromThread([self,w,data = std::move(data)]() mutable {
                if (self->terminate_) return;
                Notice ev;
                ev.id = w->id;
                ev.data = std::move(data);
                self->notify("message", ev);
            });
        };
        try {
            auto init = entry_(thread);
            detail::addSettledContinuation(init, [self,w,init] {
                if (init.rejected()) w->failure = init.reason().deepCopy();
                else if (!w->handlers.task) w->failure = error("PoolThread must register onTask");
                else if (!std::is_void_v<C> && !w->handlers.close)
                    w->failure = error("PoolThread with closeResult must register onClose");
                if (w->failure) currentLoop().stop();
                else self->owner_.postFromThread([self,w] { self->ready(w); });
            });
            loop.run();
        } catch (...) { w->failure = Thrown::fromCurrentException().deepCopy(); }
        loop.releaseExternal();
        {
            std::lock_guard lock(w->mutex);
            w->loop = nullptr;
        }
        for (auto& callback : *std::exchange(detail::workerCleanup, nullptr)) callback();
        w->handlers = {};
    }

    void ready(const W& w) {
        if (terminate_) return;
        w->phase = Phase::Idle;
        w->idleSince = Clock::now();
        if (w->previous) {
            ++counters_.restarts;
            Notice ev;
            ev.id = w->id;
            ev.attempt = w->attempts;
            ev.reason = std::move(w->previousReason);
            ev.error = *w->previous;
            w->previous.reset();
            notify("restart", ev);
        }
        pump();
    }

    void exited(const W& w) {
        w->native.join();
        owner_.releaseExternal();
        workers_.erase(w->id);
        Notice ev;
        ev.id = w->id;
        ev.reason = w->reason;
        ev.result = std::move(w->summary);
        if (w->reason == "close") summaries_[w->id] = ev.result;
        if (!terminate_ && (w->failure || w->phase != Phase::Stopping)) {
            ev.code = 1;
            ev.reason = "failure";
            ev.error = w->failure.value_or(error("WorkerPool thread stopped unexpectedly"));
            if (w->job) {
                w->job->rejectWith(ev.error);
                ++counters_.failed;
            }
            const bool restart = autoRestart_ && !closing() && w->id < policy_.high &&
                                 w->phase != Phase::Stopping && w->attempts < restartLimit;
            ev.attempt = w->attempts;
            const std::string reason = w->phase == Phase::Starting ? "startup" :
                                       w->phase == Phase::Stopping ? "cleanup" : "runtime";
            if (restart) start(w->id, w->attempts + 1, ev.error, reason);
            else {
                if (close_) closeFailure_ = ev.error;
                if (w->phase != Phase::Stopping) {
                    failedSlots_[w->id] = ev.error;
                    // A broken entry would also fail under every spare ID.
                    // Preserve healthy workers but stop speculative startups.
                    if (w->phase == Phase::Starting) startupLimit_ = live();
                    const auto remaining = capacity();
                    for (auto i = warm_.begin(); i != warm_.end();) {
                        if (i->target <= remaining) { ++i; continue; }
                        i->done.rejectWith(ev.error);
                        i = warm_.erase(i);
                    }
                    if (remaining == 0 || (closing() && !live())) rejectJobs(ev.error);
                }
            }
            ev.reason = reason;
            notify("error", ev);
            ev.reason = "failure";
        }
        notify("exit", ev);
        pump();
    }

    void dispatch(const W& w, Job job) {
        w->phase = Phase::Running;
        w->job = job.reply;
        ++w->assigned;
        cursor_ = w->id + 1;
        w->post([self = this->shared_from_this(),w,task = std::move(job.task)]() mutable {
            try {
                auto promise = w->handlers.task(std::move(task));
                detail::addSettledContinuation(promise,[self,w,promise] {
                    if (promise.rejected()) self->failed(w,promise.reason().deepCopy());
                    else {
                        auto result = clone(promise.value());
                        self->owner_.postFromThread([self,w,result = std::move(result)]() mutable {
                            if (!w->job) return;
                            auto reply = std::move(*w->job);
                            w->job.reset();
                            ++self->counters_.completed;
                            reply.fulfill(std::move(result));
                            self->complete(w);
                        });
                    }
                });
            } catch (...) { self->failed(w,Thrown::fromCurrentException().deepCopy()); }
        });
    }

    void failed(const W& w, Thrown reason) {
        owner_.postFromThread([self = this->shared_from_this(),w,reason = std::move(reason)] {
            if (self->terminate_) return;
            if (w->job) {
                ++self->counters_.failed;
                w->job->rejectWith(reason);
                w->job.reset();
            } else {
                Notice ev;
                ev.id = w->id;
                ev.reason = "broadcast";
                ev.attempt = w->attempts;
                ev.error = reason;
                self->notify("error", ev);
            }
            self->complete(w);
        });
    }

    void message(const W& w) {
        auto data = std::move(w->messages.front().second);
        w->messages.pop_front();
        w->phase = Phase::Running;
        w->post([self = this->shared_from_this(),w,data = std::move(data)]() mutable {
            try {
                auto callback = w->handlers.broadcast
                    ? w->handlers.broadcast(std::move(data)) : Promise<void>::resolve();
                detail::addSettledContinuation(callback,[self,w,callback] {
                    if (callback.rejected()) self->failed(w,callback.reason().deepCopy());
                    else self->owner_.postFromThread([self,w] { self->complete(w); });
                });
            } catch (...) { self->failed(w,Thrown::fromCurrentException().deepCopy()); }
        });
    }

    void complete(const W& w) {
        if (terminate_) return;
        w->phase = Phase::Idle;
        w->idleSince = Clock::now();
        pump();
    }

    void retire(const W& w, std::string reason) {
        w->phase = Phase::Stopping;
        w->reason = std::move(reason);
        w->post([w] {
            try {
                if (!w->handlers.close) {
                    currentLoop().stop();
                    return;
                }
                auto cleanup = w->handlers.close();
                detail::addSettledContinuation(cleanup,[w,cleanup] {
                    if (cleanup.rejected()) w->failure = cleanup.reason().deepCopy();
                    else if constexpr (!std::is_void_v<C>) w->summary = clone(cleanup.value());
                    currentLoop().stop();
                });
            } catch (...) {
                w->failure = Thrown::fromCurrentException().deepCopy();
                currentLoop().stop();
            }
        });
    }


    void rejectJobs(const Thrown& reason) {
        for (auto& job : jobs_) job.reply.rejectWith(reason);
        counters_.failed += jobs_.size();
        jobs_.clear();
    }

    unsigned live() const {
        unsigned n = 0;
        for (const auto& [id,w] : workers_) if (w->phase != Phase::Stopping) ++n;
        return n;
    }

    W nextIdle() const {
        W best;
        for (const auto& [id,w] : workers_) {
            if (w->phase != Phase::Idle) continue;
            if (!best || (!roundRobin_ && w->assigned < best->assigned) ||
                ((roundRobin_ || w->assigned == best->assigned) &&
                 id >= cursor_ && best->id < cursor_)) best = w;
        }
        return best;
    }

    void ensureCapacity(unsigned target) {
        if (terminate_ || !initialized_) return;
        unsigned id = 0;
        target = std::min(capacity(), target);
        while (workers_.size() < target) {
            while (workers_.count(id) || failedSlots_.count(id)) ++id;
            start(id);
        }
    }

    void cancelTimer() {
        if (timer_) clearTimeout(*timer_);
        timer_.reset();
    }

    // Retire at most one batch per interval. A new worker or a recently busy
    // worker must independently reach the full idle age before being eligible.
    void retireIdle(unsigned count) {
        if (count <= policy_.low || !jobs_.empty()) return;
        const auto now = Clock::now();
        const auto ms = [](Clock::duration diff) {
            return std::chrono::duration<double,std::milli>(diff).count();
        };
        auto oldest = Clock::time_point::max();
        for (const auto& [id,w] : workers_)
            if (w->phase == Phase::Idle) oldest = std::min(oldest, w->idleSince);
        if (oldest == Clock::time_point::max()) return;
        const double age = ms(now - oldest);
        double wait = policy_.interval - age;
        if (lastRetirement_) wait = std::max(wait, policy_.interval - ms(now - *lastRetirement_));
        if (wait <= 0) {
            std::vector<W> idle;
            for (auto& [id,w] : workers_) if (w->phase == Phase::Idle) idle.push_back(w);
            std::sort(idle.begin(), idle.end(), [](const W& a, const W& b) {
                return a->idleSince < b->idleSince;
            });
            unsigned retired = 0;
            for (const auto& w : idle) {
                if (retired == policy_.step || count - retired == policy_.low ||
                    ms(now - w->idleSince) < policy_.interval) break;
                retire(w,"idle");
                ++retired;
            }
            lastRetirement_ = now;
            if (retired == idle.size() || count - retired == policy_.low) return;
            wait = policy_.interval;
        }
        auto weak = this->weak_from_this();
        timer_ = setTimeout([weak] {
            if (auto self = weak.lock()) {
                self->timer_.reset();
                self->pump();
            }
        }, std::ceil(wait));
    }

    void pump() {
        if (pumping_) { repump_ = true; return; }
        pumping_ = true;
        try {
            do {
                repump_ = false;
                advance();
            } while (repump_);
        } catch (...) { pumping_ = false; throw; }
        pumping_ = false;
    }

    void advance() {
        cancelTimer();
        if (!terminate_) {
            unsigned readyCount = 0;
            unsigned busy = 0;
            unsigned assigned = 0;
            for (auto& [id,w] : workers_) {
                if (w->phase == Phase::Running) ++busy;
                if (w->job) ++assigned;
                if (w->phase == Phase::Running || w->phase == Phase::Idle) ++readyCount;
            }
            unsigned target = closing() ? 0u : policy_.low;
            for (auto i = warm_.begin(); i != warm_.end();) {
                if (i->target <= readyCount) {
                    i->done.fulfill();
                    i = warm_.erase(i);
                } else {
                    target = std::max(target, i->target);
                    ++i;
                }
            }
            auto count = live();
            while (count > policy_.high) {
                auto worker = nextIdle();
                if (!worker) break;
                retire(worker,"resize");
                --count;
            }
            // A broadcast temporarily occupies a worker but is not job demand.
            // Scaling for the broadcast itself would start a new, unconfigured
            // worker that could steal the very next task.
            ensureCapacity(std::max(target, static_cast<unsigned>(
                std::min<std::size_t>(policy_.high, jobs_.size() + assigned))));
            while (!jobs_.empty()) {
                auto worker = nextIdle();
                if (!worker) break;
                // Keep control messages ordered relative to queued tasks.
                if (!worker->messages.empty() &&
                    worker->messages.front().first < jobs_.front().sequence) {
                    message(worker);
                    ++busy;
                    continue;
                }
                auto job = std::move(jobs_.front());
                jobs_.pop_front();
                dispatch(worker,std::move(job));
                ++busy;
            }
            bool pendingMessages = false;
            for (auto& [id,w] : workers_) {
                if (w->messages.empty()) continue;
                if (w->phase == Phase::Idle) {
                    message(w);
                    ++busy;
                } else if (w->phase != Phase::Stopping) pendingMessages = true;
            }
            if (!closing() && warm_.empty()) retireIdle(live());
            if (jobs_.empty() && !pendingMessages && !busy && warm_.empty()) {
                for (auto& p : waits_) p.fulfill();
                waits_.clear();
                if (close_)
                    for (auto& [id,w] : workers_)
                        if (w->phase == Phase::Idle) retire(w,"close");
            }
        }
        if (!workers_.empty() || !closing()) return;
        if (terminate_) terminate_->fulfill();
        if (close_ && !close_->settled()) {
            if (closeFailure_) close_->rejectWith(*closeFailure_);
            else if constexpr (std::is_void_v<C>) close_->fulfill();
            else {
                auto result = makeArray<Slot<C>>();
                for (auto& [id,value] : summaries_) result->push_back(std::move(value));
                summaries_.clear();
                close_->fulfill(std::move(result));
            }
        }
        listeners_.clear();
    }

public:
    template<class F>
    State(F entry, const PoolOptions& options)
        : entry_([entry](Thread& thread) { return pool_detail::invoke<void>(entry,thread); }),
          roundRobin_(options.roundRobin), autoRestart_(options.autoRestart) {
        policy_.update(options);
    }
    void on(std::string name, std::function<void(Notice)> listener) {
        if (closing()) throw closedError();
        listeners_[std::move(name)].push_back(std::move(listener));
    }
    PoolInfo info() const {
        auto info = counters_;
        info.min = policy_.low;
        info.max = policy_.high;
        info.pending = static_cast<double>(jobs_.size());
        for (auto& [id,w] : workers_) {
            switch (w->phase) {
                case Phase::Idle: ++info.idle; break;
                case Phase::Starting: ++info.starting; break;
                case Phase::Running: ++info.active; break;
                case Phase::Stopping: ++info.stopping; break;
            }
        }
        info.size = info.active + info.idle;
        if (closing()) info.state = workers_.empty() ? "closed" : "closing";
        else if (initialized_) info.state = info.starting ? "starting" : "running";
        return info;
    }
    Promise<void> initialize() { return warm(policy_.low); }

    Promise<void> warm(double n) {
        if (closing()) return Promise<void>::reject(closedError());
        const unsigned target = Policy::count(n, "warm expects a nonnegative worker count");
        if (target > policy_.high)
            return Promise<void>::reject(error("warm exceeds WorkerPool size.max"));
        if (std::max(target,policy_.low) > capacity())
            return Promise<void>::reject(failedSlots_.begin()->second);
        initialized_ = true;
        auto reply = Promise<void>::pending();
        warm_.push_back({std::max(target,policy_.low),reply});
        pump();
        return reply;
    }

    Promise<void> resize(PoolOptions options) {
        if (closing()) return Promise<void>::reject(closedError());
        policy_.update(options);
        for (auto i = warm_.begin(); i != warm_.end();) {
            if (i->target > policy_.high) {
                i->done.rejectWith(error("WorkerPool maximum reduced while warming"));
                i = warm_.erase(i);
            } else ++i;
        }
        return initialize();
    }

    Promise<R> run(const Q& task) {
        if (closing()) return Promise<R>::reject(closedError());
        if (!capacity()) return Promise<R>::reject(failedSlots_.begin()->second);
        initialized_ = true;
        auto reply = Promise<R>::pending();
        jobs_.push_back({clone(task),reply,sequence_++});
        pump();
        return reply;
    }

    void broadcast(const Slot<In>& data) {
        if (closing()) throw closedError();
        if (!initialized_) throw error("await pool.initialize() before broadcasting");
        const auto order = sequence_++;
        for (const auto& [id,w] : workers_) {
            if (w->phase != Phase::Stopping) w->messages.emplace_back(order,clone(data));
        }
        pump();
    }

    Promise<void> whenIdle() {
        if (terminate_) return Promise<void>::reject(closedError());
        auto promise = Promise<void>::pending();
        waits_.push_back(promise);
        pump();
        return promise;
    }

    Promise<Close> close() {
        if (close_) return *close_;
        if (terminate_) return Promise<Close>::reject(closedError());
        close_.emplace();
        pump();
        return *close_;
    }
    Promise<void> terminate() {
        if (terminate_) return *terminate_;
        terminate_.emplace();
        auto reason = closedError();
        closeFailure_ = reason;
        rejectJobs(reason);
        for (auto& waiter : warm_) waiter.done.rejectWith(reason);
        warm_.clear();
        for (auto& waiter : waits_) waiter.rejectWith(reason);
        waits_.clear();
        for (const auto& [id,w] : workers_) {
            if (w->job) {
                w->job->rejectWith(reason);
                ++counters_.failed;
                w->job.reset();
            }
            w->phase = Phase::Stopping;
            w->reason = "terminate";
            w->stop();
        }
        pump();
        return *terminate_;
    }
};

// Only the owner-side handles keep this token alive. Workers keep the state
// until exit, never the token, so abandoning an initialized pool stops it.
template<class S>
struct Handle {
    std::shared_ptr<S> state;
    explicit Handle(std::shared_ptr<S> p) : state(std::move(p)) {}
    S* operator->() const { return state.get(); }
    ~Handle() {
        if (state && state->info().state != "closed" && state->info().state != "closing")
            state->terminate();
    }
};

} // namespace pool_detail

template<class In, class Out, class Q, class R, class C, class F>
auto makePool(F entry, PoolOptions options) {
    using S = pool_detail::State<In,Out,Q,R,C>;
    // An aliasing shared pointer makes a pool cheap to pass between modules,
    // but the state itself remains confined to the constructing event loop.
    auto token = std::make_shared<pool_detail::Handle<S>>(std::make_shared<S>(entry, options));
    return std::shared_ptr<S>(token,token->state.get());
}

} // namespace cp3::runtime
