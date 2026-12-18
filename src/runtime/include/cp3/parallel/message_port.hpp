#pragma once

#include <cstddef>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "cp3/async/eventloop.hpp"
#include "cp3/core/error.hpp"
#include "cp3/core/value.hpp"

namespace cp3::runtime {

namespace detail {

template <class Payload>
class MessageMailbox : public std::enable_shared_from_this<MessageMailbox<Payload>> {
public:
    using Listener = std::function<void(const Payload&)>;
    using ErrorListener = std::function<void(const Thrown&)>;

    ~MessageMailbox() { close(); }

    bool send(const Payload& value) {
        // Clone on the sending thread, before the receiver can see the value.
        auto copy = cp3::runtime::clone(value);
        std::lock_guard lock(mutex_);
        if (closed_) return false;
        queued_.push_back(std::move(copy));
        schedule();
        return true;
    }

    void listen(EventLoop& loop, Listener listener, ErrorListener onError) {
        auto handlers = std::make_shared<Handlers>(
            Handlers{std::move(listener), std::move(onError)});
        std::shared_ptr<Handlers> previous;
        std::lock_guard lock(mutex_);
        if (closed_) return;
        previous = unbind();
        if (!handlers->message) return;
        binding_ = loop.bindThreadProducer();
        handlers_ = std::move(handlers);
        schedule();
    }

    void detach() {
        std::shared_ptr<Handlers> previous;
        std::lock_guard lock(mutex_);
        previous = unbind();
    }

    void close() {
        std::list<Payload> discarded;
        std::shared_ptr<Handlers> previous;
        {
            std::lock_guard lock(mutex_);
            closed_ = true;
            previous = unbind();
            discarded.swap(queued_);
        }
    }

private:
    struct Handlers {
        Listener message;
        ErrorListener error;
    };

    // The mailbox mutex covers both queue insertion and setting the posted
    // bit. The recipient clears it only after observing the queue empty.
    void schedule() {
        if (!binding_ || posted_ || queued_.empty()) return;
        posted_ = binding_->post([weak = this->weak_from_this(), epoch = epoch_] {
            if (auto mailbox = weak.lock()) mailbox->drain(epoch);
        });
    }

    std::shared_ptr<Handlers> unbind() {
        ++epoch_;
        posted_ = false;
        if (binding_) {
            binding_->release();
            binding_.reset();
        }
        return std::move(handlers_);
    }

    void drain(std::size_t epoch) {
        for (;;) {
            std::shared_ptr<Handlers> handlers;
            std::optional<Payload> value;
            {
                std::lock_guard lock(mutex_);
                if (epoch != epoch_) return;
                if (queued_.empty()) {
                    posted_ = false;
                    return;
                }
                handlers = handlers_;
                value.emplace(std::move(queued_.front()));
                queued_.pop_front();
            }
            try {
                handlers->message(*value);
            } catch (...) {
                if (handlers->error) {
                    try {
                        handlers->error(Thrown::fromCurrentException());
                    } catch (...) {
                        // A failing error listener must not strand the mailbox.
                    }
                }
            }
        }
    }

    std::mutex mutex_;
    std::list<Payload> queued_;
    std::shared_ptr<EventLoop::ThreadBinding> binding_;
    std::shared_ptr<Handlers> handlers_;
    std::size_t epoch_ = 0;
    bool posted_ = false;
    bool closed_ = false;
};

}  // namespace detail

template <class In, class Out = In>
struct MessageChannel;

// A move-only endpoint. Transfer removes the existing listener and loop
// binding while keeping messages already queued for the receiving owner.
template <class In, class Out = In>
class MessagePort {
    using Inbox = detail::MessageMailbox<In>;
    using Peer = detail::MessageMailbox<Out>;

public:
    using Listener = typename Inbox::Listener;
    using ErrorListener = typename Inbox::ErrorListener;

    MessagePort(MessagePort&&) noexcept = default;
    MessagePort& operator=(MessagePort&& other) {
        if (this != &other) {
            close();
            inbox_ = std::move(other.inbox_);
            peer_ = std::move(other.peer_);
        }
        return *this;
    }
    ~MessagePort() { close(); }

    void onMessage(EventLoop& loop, Listener listener, ErrorListener onError = {}) {
        if (inbox_) inbox_->listen(loop, std::move(listener), std::move(onError));
    }

    bool postMessage(const Out& value) const {
        if (!inbox_) return false;
        if (auto peer = peer_.lock()) return peer->send(value);
        return false;
    }

    MessagePort transfer() {
        if (inbox_) inbox_->detach();
        return std::move(*this);
    }

    void close() {
        if (!inbox_) return;
        inbox_->close();
        inbox_.reset();
        peer_.reset();
    }

private:
    friend struct MessageChannel<In, Out>;
    friend struct MessageChannel<Out, In>;

    MessagePort(std::shared_ptr<Inbox> inbox, std::weak_ptr<Peer> peer)
        : inbox_(std::move(inbox)), peer_(std::move(peer)) {}

    std::shared_ptr<Inbox> inbox_;
    std::weak_ptr<Peer> peer_;
};

template <class In, class Out>
struct MessageChannel {
    MessagePort<In, Out> port1;
    MessagePort<Out, In> port2;

    MessageChannel() : MessageChannel(std::make_shared<detail::MessageMailbox<In>>(),
                                      std::make_shared<detail::MessageMailbox<Out>>()) {}

private:
    MessageChannel(std::shared_ptr<detail::MessageMailbox<In>> first,
                   std::shared_ptr<detail::MessageMailbox<Out>> second)
        : port1(first, second), port2(second, first) {}
};

// Typed, in-process broadcast. A payload type scopes the native registry so
// unrelated native consumers cannot deliver incompatible values to a name.
template <class Payload>
class BroadcastChannel {
    using Inbox = detail::MessageMailbox<Payload>;

    struct Registry {
        std::mutex mutex;
        std::unordered_map<std::string, std::vector<std::weak_ptr<Inbox>>> names;
    };

    static Registry& registry() {
        static Registry value;
        return value;
    }

public:
    using Listener = typename Inbox::Listener;
    using ErrorListener = typename Inbox::ErrorListener;

    explicit BroadcastChannel(std::string name) : name_(std::move(name)) {
        auto& bus = registry();
        std::lock_guard lock(bus.mutex);
        bus.names[name_].push_back(inbox_);
    }

    BroadcastChannel(const BroadcastChannel&) = delete;
    BroadcastChannel& operator=(const BroadcastChannel&) = delete;
    ~BroadcastChannel() { close(); }

    void onMessage(EventLoop& loop, Listener listener, ErrorListener onError = {}) {
        if (inbox_) inbox_->listen(loop, std::move(listener), std::move(onError));
    }

    void postMessage(const Payload& value) const {
        if (!inbox_) return;
        std::vector<std::shared_ptr<Inbox>> receivers;
        {
            auto& bus = registry();
            std::lock_guard lock(bus.mutex);
            for (const auto& receiver : bus.names.at(name_)) {
                if (auto target = receiver.lock(); target && target != inbox_) {
                    receivers.push_back(std::move(target));
                }
            }
        }
        for (const auto& receiver : receivers) receiver->send(value);
    }

    void close() {
        if (!inbox_) return;
        inbox_->close();
        auto& bus = registry();
        std::lock_guard lock(bus.mutex);
        auto entry = bus.names.find(name_);
        std::erase_if(entry->second, [&](const auto& receiver) {
            auto target = receiver.lock();
            return !target || target == inbox_;
        });
        if (entry->second.empty()) bus.names.erase(entry);
        inbox_.reset();
    }

private:
    std::string name_;
    std::shared_ptr<Inbox> inbox_ = std::make_shared<Inbox>();
};

}  // namespace cp3::runtime
