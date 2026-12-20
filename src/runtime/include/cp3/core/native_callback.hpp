#pragma once

#include <array>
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
#include <unordered_map>
#include <vector>

#include "cp3/core/runtime.hpp"
#include "cp3/async/eventloop.hpp"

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


// The SDK owns a raw function address until its documented termination call.
// A live slot holds a reference regardless of the CP3 handle's lexical scope.
// release() is valid only once the SDK has stopped invoking that address.
class RetainedNativeCallbackBase {
public:
    virtual ~RetainedNativeCallbackBase() = default;
    virtual void release() noexcept = 0;
    virtual void rethrowIfFailed() = 0;
};

template <class Pointer>
class RetainedNativeCallback;

template <class R, class... Args>
class RetainedNativeCallback<R (*)(Args...)> final : public RetainedNativeCallbackBase {
    using Bridge = RetainedNativeCallback;
    using Pointer = R (*)(Args...);
    // Only copied C scalars and NUL-terminated C strings can survive a foreign
    // thread's callback frame. Opaque addresses and output pointers need an
    // explicit SDK contract instead of deferred execution.
    static constexpr bool kQueueable = std::is_void_v<R> &&
        ((std::is_same_v<Args, const char*> || (!std::is_pointer_v<Args> &&
                                              std::is_trivially_copyable_v<Args>)) && ...);
    static constexpr std::size_t kSlots = 128;

public:
    template <class Callback>
    static std::shared_ptr<Bridge> create(Callback&& callback) {
        auto bridge = std::shared_ptr<Bridge>(new Bridge(std::forward<Callback>(callback)));
        {
            const std::lock_guard lock(slotsMutex_);
            for (std::size_t i = 0; i < slots_.size(); ++i) {
                if (!slots_[i]) {
                    bridge->slot_ = i;
                    slots_[i] = bridge;
                    return bridge;
                }
            }
        }
        bridge->release();
        throw TypeError("too many active retained native callbacks with this signature");
    }

    Pointer pointer() const { return trampolines_[slot_]; }

    void release() noexcept override {
        if (!active_) return;
        active_ = false;
        {
            const std::lock_guard lock(slotsMutex_);
            if (slot_ < slots_.size() && slots_[slot_].get() == this) {
                slots_[slot_].reset();
            }
        }
        if (producer_) producer_->release();
        // Owner-only destruction of CP3 captures. An executing owner callback
        // has its own shared copy of the listener until its invocation ends.
        call_.reset();
    }

    void rethrowIfFailed() override {
        std::exception_ptr failure;
        {
            const std::lock_guard lock(errorMutex_);
            failure = std::exchange(error_, nullptr);
        }
        if (failure) std::rethrow_exception(failure);
    }

private:
    using Listener = std::function<R(Args...)>;
    template <class Callback>
    explicit RetainedNativeCallback(Callback&& callback)
        : call_(std::make_shared<Listener>(std::forward<Callback>(callback))) {
        if constexpr (kQueueable) producer_ = currentLoop().bindThreadProducer();
    }

    void rememberFailure(std::exception_ptr error) noexcept {
        const std::lock_guard lock(errorMutex_);
        if (!error_) error_ = std::move(error);
    }

    template <class Original, class Value>
    static decltype(auto) restorePayload(Value& value) {
        if constexpr (std::is_same_v<Original, const char*>) return value.c_str();
        else return value;
    }

    R invokeOwner(Args... args) noexcept {
        const auto listener = call_;
        if (listener) {
            try {
                if constexpr (std::is_void_v<R>) {
                    (*listener)(std::forward<Args>(args)...);
                    return;
                } else {
                    return (*listener)(std::forward<Args>(args)...);
                }
            } catch (...) {
                rememberFailure(std::current_exception());
            }
        }
        if constexpr (!std::is_void_v<R>) return R{};
    }

    template <std::size_t Index>
    static R invoke(Args... args) noexcept {
        return deliver(Index, std::forward<Args>(args)...);
    }

    // Only the tiny entry point needs a distinct address for each live slot.
    static R deliver(std::size_t index, Args... args) noexcept {
        std::shared_ptr<Bridge> bridge;
        {
            const std::lock_guard lock(slotsMutex_);
            bridge = slots_[index];
        }
        if (bridge) {
            if (bridge->owner_ == std::this_thread::get_id()) {
                return bridge->invokeOwner(std::forward<Args>(args)...);
            }
            try {
                if constexpr (kQueueable) {
                    auto payload = std::tuple<detail::QueuedPayloadValue<Args>...>(
                        detail::snapshotQueuedPayload(args)...);
                    bridge->producer_->post(Task([bridge, payload = std::move(payload)]() mutable {
                        std::apply([&](auto&... values) {
                            bridge->invokeOwner(restorePayload<Args>(values)...);
                        }, payload);
                    }));
                } else {
                    throw TypeError("native callback requires its owning thread or a queued scalar notification");
                }
            } catch (...) {
                bridge->rememberFailure(std::current_exception());
            }
        }
        if constexpr (!std::is_void_v<R>) return R{};
    }

    template <std::size_t... Index>
    static constexpr auto trampolines(std::index_sequence<Index...>) {
        return std::array<Pointer, sizeof...(Index)>{&invoke<Index>...};
    }
    static inline std::mutex slotsMutex_;
    static inline std::array<std::shared_ptr<Bridge>, kSlots> slots_{};
    static inline constexpr auto trampolines_ = trampolines(std::make_index_sequence<kSlots>{});
    std::size_t slot_ = kSlots;
    const std::thread::id owner_ = std::this_thread::get_id();
    std::shared_ptr<Listener> call_;
    std::shared_ptr<EventLoop::ThreadBinding> producer_;
    bool active_ = true;
    std::mutex errorMutex_;
    std::exception_ptr error_;
};

class NativeCallbackRegistrationState {
public:
    NativeCallbackRegistrationState() = default;
    NativeCallbackRegistrationState(const NativeCallbackRegistrationState&) = delete;
    NativeCallbackRegistrationState& operator=(const NativeCallbackRegistrationState&) = delete;

    ~NativeCallbackRegistrationState() {
        // C never received the callback if argument preparation failed.
        if (!committed_) {
            for (const auto& bridge : bridges_) bridge->release();
        }
    }

    template <class Pointer, class Callback>
    auto add(Callback&& callback) {
        auto bridge = RetainedNativeCallback<Pointer>::create(std::forward<Callback>(callback));
        try {
            bridges_.push_back(bridge);
        } catch (...) {
            bridge->release();
            throw;
        }
        return bridge->pointer();
    }

    void commit() noexcept { committed_ = true; }

    void release() {
        if (owner_ != std::this_thread::get_id())
            throw TypeError("native callback registrations belong to their creating thread");
        auto releasing = std::move(bridges_);
        bridges_.clear();
        for (const auto& bridge : releasing) bridge->release();
        for (const auto& bridge : releasing) bridge->rethrowIfFailed();
    }

private:
    std::vector<std::shared_ptr<RetainedNativeCallbackBase>> bridges_;
    const std::thread::id owner_ = std::this_thread::get_id();
    bool committed_ = false;
};

template <class Result>
class NativeCallbackRegistration : public NativeCallbackRegistrationState {
public:
    Result result;
};

template <>
class NativeCallbackRegistration<void> : public NativeCallbackRegistrationState {};

// A validated lifetime group describes all outstanding registrations cleared by
// the release operation. The SDK must guarantee quiescence before it returns.
inline auto& nativeCallbackGroups() {
    static thread_local std::unordered_map<std::string,
        std::vector<std::shared_ptr<NativeCallbackRegistrationState>>> groups;
    return groups;
}

inline void retainNativeCallbacks(const std::string& group,
                                  std::shared_ptr<NativeCallbackRegistrationState> registration) {
    nativeCallbackGroups()[group].push_back(std::move(registration));
}

inline void releaseNativeCallbacks(const std::string& group) {
    auto& groups = nativeCallbackGroups();
    const auto found = groups.find(group);
    if (found == groups.end()) return;
    auto registrations = std::move(found->second);
    groups.erase(found);
    std::exception_ptr failure;
    for (const auto& registration : registrations) {
        try {
            registration->release();
        } catch (...) {
            if (!failure) failure = std::current_exception();
        }
    }
    if (failure) std::rethrow_exception(failure);
}

}  // namespace cp3::runtime
