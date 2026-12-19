#pragma once

#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>

#include "cp3/core/runtime.hpp"

namespace cp3::runtime {

class NativeCallbackSubscription {
public:
    virtual ~NativeCallbackSubscription() = default;
    virtual std::size_t dispatch() = 0;
    virtual void close() = 0;
};

namespace detail {

template <class T>
using QueuedPayloadValue = std::conditional_t<std::is_same_v<T, const char*>, std::string, T>;

template <class T>
QueuedPayloadValue<T> snapshotQueuedPayload(T value) {
    if constexpr (std::is_same_v<T, const char*>) return nativeString(value);
    else return value;
}

template <class Pointer, class PayloadIndices>
class QueuedNativeCallback;

template <class... Args, std::size_t... Index>
class QueuedNativeCallback<void (*)(Args...), std::index_sequence<Index...>> final
    : public NativeCallbackSubscription {
    using Pointer = void (*)(Args...);
    using Arguments = std::tuple<Args...>;
    static_assert(std::is_same_v<std::tuple_element_t<sizeof...(Args) - 1, Arguments>, void*>);
    using Payload = std::tuple<QueuedPayloadValue<std::tuple_element_t<Index, Arguments>>...>;
    using Listener = std::function<void(QueuedPayloadValue<std::tuple_element_t<Index, Arguments>>...)>;
    using Start = void (*)(Pointer, void*);
    using Stop = void (*)(void*);

public:
    QueuedNativeCallback(Stop stop, Listener listener)
        : stop_(stop), listener_(std::make_shared<Listener>(std::move(listener))) {}

    QueuedNativeCallback(const QueuedNativeCallback&) = delete;
    QueuedNativeCallback& operator=(const QueuedNativeCallback&) = delete;
    ~QueuedNativeCallback() override { stop(); }

    // Native unregister must prevent future calls and wait for callbacks that
    // are still running. The callback's context stays live through unregister.
    void start(Start begin) {
        registered_ = true;
        begin(&enqueue, this);
    }

    std::size_t dispatch() override {
        requireOwner();
        std::size_t budget;
        {
            const std::lock_guard lock(mutex_);
            if (failure_) std::rethrow_exception(std::exchange(failure_, nullptr));
            if (std::exchange(overflowed_, false)) {
                throw ::cp3::RangeError("native callback queue capacity exceeded");
            }
            budget = pending_.size();
        }

        std::size_t dispatched = 0;
        while (dispatched < budget && listener_) {
            Payload value;
            {
                const std::lock_guard lock(mutex_);
                if (pending_.empty()) break;
                value = std::move(pending_.front());
                pending_.pop_front();
            }
            // The listener may call close(). Keep it alive through this call.
            const auto listener = listener_;
            std::apply(*listener, std::move(value));
            ++dispatched;
        }
        return dispatched;
    }

    void close() override {
        requireOwner();
        stop();
    }

private:
    static constexpr std::size_t kCapacity = 1024;

    static void enqueue(Args... args) noexcept {
        auto arguments = std::tie(args...);
        auto* bridge = static_cast<QueuedNativeCallback*>(std::get<sizeof...(Args) - 1>(arguments));
        const std::lock_guard lock(bridge->mutex_);
        if (bridge->pending_.size() >= kCapacity) {
            bridge->overflowed_ = true;
            return;
        }
        try {
            bridge->pending_.emplace_back(snapshotQueuedPayload(std::get<Index>(arguments))...);
        } catch (...) {
            if (!bridge->failure_) bridge->failure_ = std::current_exception();
        }
    }

    void requireOwner() const {
        if (std::this_thread::get_id() != owner_) {
            throw ::cp3::TypeError("native callback subscriptions belong to their creating thread");
        }
    }

    void stop() noexcept {
        if (!std::exchange(registered_, false)) return;
        // No queue lock is held while unregister waits on an in-flight callback.
        stop_(this);
        listener_.reset();
        pending_.clear();
        failure_ = nullptr;
        overflowed_ = false;
    }

    const Stop stop_;
    const std::thread::id owner_ = std::this_thread::get_id();
    std::shared_ptr<Listener> listener_;
    bool registered_ = false;

    std::mutex mutex_;
    std::deque<Payload> pending_;
    std::exception_ptr failure_;
    bool overflowed_ = false;
};

}  // namespace detail

template <class... Args, class Listener>
std::shared_ptr<NativeCallbackSubscription> startQueuedNativeCallback(
    void (*start)(void (*)(Args...), void*), void (*stop)(void*), Listener&& listener) {
    static_assert(sizeof...(Args) != 0);
    using Callback = detail::QueuedNativeCallback<void (*)(Args...),
                                                  std::make_index_sequence<sizeof...(Args) - 1>>;
    auto result = std::make_shared<Callback>(stop, std::forward<Listener>(listener));
    result->start(start);
    return result;
}

}  // namespace cp3::runtime
