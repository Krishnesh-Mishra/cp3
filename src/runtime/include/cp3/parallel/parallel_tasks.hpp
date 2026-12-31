// Public template surface included by parallel.hpp after the range kernels.
#pragma once

#include <any>
#include <deque>
#include <initializer_list>
#include <optional>
#include <unordered_map>
#include <variant>

#include "cp3/async/promise.hpp"

namespace cp3::runtime {

struct ParallelError final : ::cp3::Error {
    std::any results;
    Array<double> failedIndices = makeArray<double>();
    Array<Ref<::cp3::Error>> errors = makeArray<Ref<::cp3::Error>>();

    ParallelError() {
        name = "ParallelError";
        message = "One or more parallel tasks failed";
        refreshStack();
    }
};

inline Ref<ParallelError> asParallelError(const Ref<::cp3::Error>& error) {
    if (auto group = std::dynamic_pointer_cast<ParallelError>(error)) return group;
    throw Thrown::makeError(error);
}

template<class... Ts>
const auto& partialResults(const Ref<ParallelError>& error) {
    using Slots = std::tuple<std::optional<Ts>...>;
    if (auto* slots = std::any_cast<Slots>(&error->results)) return *slots;
    throw Thrown::makeError(error);
}

namespace detail {

void enqueueParallel(std::function<void()> work);

template<class T>
using TaskValue = std::conditional_t<std::is_void_v<T>, Undefined, std::decay_t<T>>;

// Distinct slots are independent C++ objects. Catch inside the task so
// oneTBB cannot cancel the other closures before we collect their results.
template<std::size_t I, class Results, class Tasks, class Failures>
void invokeSlot(Results& slots, Tasks& tasks, Failures& failures) {
    try {
        auto& f = std::get<I>(tasks);
        if constexpr (std::is_void_v<std::invoke_result_t<decltype(f)>>) {
            f();
            std::get<I>(slots).emplace(undefined);
        } else {
            std::get<I>(slots).emplace(f());
        }
    } catch (...) {
        failures[I] = std::current_exception();
    }
}

template<class... Fs, std::size_t... I>
auto runTuple(std::tuple<Fs...>& tasks, std::index_sequence<I...>) {
    using Result = std::tuple<TaskValue<std::invoke_result_t<Fs>>...>;
    std::tuple<std::optional<TaskValue<std::invoke_result_t<Fs>>>...> slots;
    std::array<std::exception_ptr, sizeof...(I)> failures{};
    parallelChunks(sizeof...(I), [&](std::size_t i) {
        ((i == I ? (invokeSlot<I>(slots, tasks, failures), true) : false) || ...);
    });
    Ref<ParallelError> error;
    for (std::size_t i = 0; i < failures.size(); ++i) {
        if (!failures[i]) continue;
        if (!error) error = makeRef<ParallelError>();
        error->failedIndices->push_back(static_cast<double>(i));
        try {
            std::rethrow_exception(failures[i]);
        } catch (...) {
            error->errors->push_back(Thrown::fromCurrentException().asError());
        }
    }
    if (error) {
        error->cause = error->errors->front();
        error->results = std::move(slots);
        throw Thrown::makeError(std::move(error));
    }
    return Result{std::move(*std::get<I>(slots))...};
}

// Only the owning loop touches this table. A ticket owns the storage, so
// addresses cannot be recycled while work is in flight. No per-element lock.
struct Borrow {
    std::shared_ptr<const void> storage;
    bool write;
};
struct Access {
    std::size_t readers = 0;
    bool writing = false;
    std::deque<Promise<void>> waiting;
    std::shared_ptr<const void> waitingStorage;
};
inline auto& borrowTable() {
    static thread_local std::unordered_map<const void*, Access> active;
    return active;
}

[[noreturn]] inline void conflict() {
    auto e = makeRef<::cp3::Error>("Data is in use by a parallel operation. Await completion or check parallel.isIdle first.");
    e->name = "ParallelAccessError";
    throw Thrown::makeError(std::move(e));
}

inline bool idle(const void* key) {
    auto& table = borrowTable();
    const auto it = table.find(key);
    return it == table.end() || (!it->second.readers && !it->second.writing);
}

inline void wake(const void* key) {
    auto& table = borrowTable();
    auto it = table.find(key);
    if (it == table.end()) return;
    auto& access = it->second;
    if (access.readers || access.writing) return;
    if (access.waiting.empty()) {
        table.erase(it);
        return;
    }
    auto next = std::move(access.waiting.front());
    access.waiting.pop_front();
    auto retained = access.waitingStorage;
    next.fulfill();
    // Revisit after the continuation has had the chance to take a new loan.
    currentLoop().post([retained = std::move(retained)] { wake(retained.get()); });
}

inline void release(const std::vector<Borrow>& captures) {
    for (const auto& item : captures) {
        auto& access = borrowTable().at(item.storage.get());
        if (item.write) access.writing = false;
        else --access.readers;
        wake(item.storage.get());
    }
}

// A source-level alias can name the same storage twice. The checker marks
// all known aliases of a written buffer exclusive. A dynamically discovered
// input/output alias has no independent-index proof, so reject it before work.
inline void normalize(std::vector<Borrow>& captures) {
    for (std::size_t i = 0; i < captures.size(); ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            if (captures[j].storage != captures[i].storage) continue;
            if (captures[j].write != captures[i].write) conflict();
            captures.erase(captures.begin() + i);
            --i;
            break;
        }
    }
}

inline void acquire(std::vector<Borrow>& captures) {
    normalize(captures);
    auto& table = borrowTable();
    for (auto& item : captures) {
        const auto it = table.find(item.storage.get());
        if (it != table.end() && (it->second.writing || (item.write && it->second.readers)))
            conflict();
    }
    for (auto& item : captures) {
        auto& access = table[item.storage.get()];
        if (item.write) access.writing = true;
        else ++access.readers;
    }
}
} // namespace detail

template<class... Fs>
auto parallelRun(Fs&&... fs) {
    auto tasks = std::forward_as_tuple(fs...);
    return detail::runTuple(tasks, std::index_sequence_for<Fs...>{});
}

template<class E, class F>
auto parallelMap(const Array<E>& input, F body) {
    auto apply = [&](std::int64_t index) {
        if constexpr (std::is_invocable_v<F&, E, std::int64_t>)
            return body((*input)[index], index);
        else return body((*input)[index]);
    };
    using R = decltype(apply(0));
    auto values = makeArray<R>();
    values->resize(input->size());
    if constexpr (std::is_same_v<R, bool>) {
        // vector<bool> packs multiple logical slots into one word.
        for (std::size_t i = 0; i < values->size(); ++i) (*values)[i] = apply(i);
    } else if constexpr (std::is_arithmetic_v<E> && !std::is_same_v<E, bool> &&
                         std::is_arithmetic_v<R>) {
        // The new output cannot alias the input. Hoist both spans out of
        // the loop to expose contiguous loads and stores to auto-vectorization.
        // Do not relax IEEE arithmetic or assume that a callback is pure.
        const auto* source = input->data();
        auto* output = values->data();
        parallelFor(0, static_cast<std::int64_t>(values->size()), [=, &body](std::int64_t i) {
            if constexpr (std::is_invocable_v<F&, E, std::int64_t>)
                output[i] = body(source[i], i);
            else output[i] = body(source[i]);
        });
    } else {
        parallelFor(0, static_cast<std::int64_t>(values->size()),
                    [&](std::int64_t i) { (*values)[i] = apply(i); });
    }
    return values;
}

// A blocking call cannot interleave with another turn on its owner loop,
// but it can overlap an earlier asynchronous submission. Check identities
// at entry without retaining the inputs or registering any extra readers.
struct ParallelInput {
    const void* address;
    bool write;
};

inline void parallelValidate(std::initializer_list<ParallelInput> inputs) {
    const auto& active = detail::borrowTable();
    for (auto i = inputs.begin(); i != inputs.end(); ++i) {
        if (!active.empty()) {
            const auto it = active.find(i->address);
            if (it != active.end() &&
                (it->second.writing || (i->write && it->second.readers))) detail::conflict();
        }
        for (auto j = inputs.begin(); j != i; ++j) {
            if (j->address == i->address && j->write != i->write) detail::conflict();
        }
    }
}

template<class T>
detail::Borrow parallelBorrow(const std::shared_ptr<T>& data, bool write) {
    return {data, write};
}

template<class T>
bool parallelIsIdle(const std::shared_ptr<T>& data) { return detail::idle(data.get()); }

template<class T>
Promise<void> parallelWhenIdle(const std::shared_ptr<T>& data) {
    auto& access = detail::borrowTable()[data.get()];
    access.waitingStorage = data;
    auto promise = Promise<void>::pending();
    access.waiting.push_back(promise);
    if (access.waiting.size() == 1) detail::wake(data.get());
    return promise;
}

template<class T>
std::shared_ptr<T> parallelWrite(std::shared_ptr<T> data) {
    if (!parallelIsIdle(data)) detail::conflict();
    return data;
}

// Promise bookkeeping, releasing borrows and running continuations all
// happen on the loop that submitted the job. Only the kernel runs on TBB.
template<class F, class... Args>
auto parallelSubmit(std::vector<detail::Borrow> captures, F kernel, Args... args) {
    using R = std::invoke_result_t<F, Args...>;
    struct Job {
        std::vector<detail::Borrow> captures;
        Promise<R> promise = Promise<R>::pending();
        std::optional<detail::TaskValue<R>> value;
        std::exception_ptr failure;
        explicit Job(std::vector<detail::Borrow> data) : captures(std::move(data)) {}
        void finish() {
            detail::release(captures);
            if (failure) {
                try { std::rethrow_exception(failure); }
                catch (...) { promise.rejectWith(Thrown::fromCurrentException()); }
            } else if constexpr (std::is_void_v<R>) promise.fulfill();
            else promise.fulfill(std::move(*value));
        }
    };
    auto job = std::make_shared<Job>(std::move(captures));
    auto* loop = &currentLoop();
    detail::acquire(job->captures);
    loop->retainExternal();
    try {
        detail::enqueueParallel([job, loop, kernel, inputs = std::make_tuple(std::move(args)...)]() mutable {
            try {
                if constexpr (std::is_void_v<R>) std::apply(kernel, std::move(inputs));
                else job->value.emplace(std::apply(kernel, std::move(inputs)));
            } catch (...) {
                job->failure = std::current_exception();
            }
            loop->postFromThread([job, loop]() {
                loop->releaseExternal();
                job->finish();
            });
        });
    } catch (...) {
        loop->releaseExternal();
        detail::release(job->captures);
        throw;
    }
    return job->promise;
}

} // namespace cp3::runtime
