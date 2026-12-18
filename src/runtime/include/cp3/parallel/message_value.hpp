#pragma once

#include "cp3/parallel/message_port.hpp"

namespace cp3::runtime {

// CP3 bindings can have local aliases. They share an endpoint's ownership
// state; explicit transfer invalidates every alias before moving the endpoint.
template <class In, class Out = In>
class MessagePortValue {
    using Port = MessagePort<In, Out>;
    using Listener = typename Port::Listener;
    using ErrorListener = std::function<void(const std::string&)>;
    struct State {
        explicit State(Port value, bool pending)
            : port(std::move(value)), transferable(pending) {}
        std::optional<Port> port;
        Listener message;
        ErrorListener error;
        bool transferable;
    };

public:
    MessagePortValue() = default;
    explicit MessagePortValue(Port port, bool pending = false)
        : state_(std::make_shared<State>(std::move(port), pending)) {}

    bool postMessage(const Out& value) const {
        return valid() && state_->port->postMessage(value);
    }

    Undefined onMessage(Listener listener) const {
        requireValid();
        state_->message = std::move(listener);
        bind();
        return undefined;
    }

    Undefined onError(ErrorListener listener) const {
        requireValid();
        state_->error = std::move(listener);
        bind();
        return undefined;
    }

    Undefined close() const {
        if (valid()) {
            state_->port.reset();
            state_->message = {};
            state_->error = {};
        }
        return undefined;
    }

    MessagePortValue transfer() const {
        requireValid();
        return moveEndpoint(true);
    }

    MessagePortValue receiveTransfer() const {
        requireValid();
        if (!state_->transferable) {
            throw Thrown::make("MessagePort must be explicitly transferred");
        }
        return moveEndpoint(false);
    }

private:
    bool valid() const { return state_ && state_->port.has_value(); }

    void requireValid() const {
        if (!valid()) throw Thrown::make("MessagePort is closed or transferred");
    }

    MessagePortValue moveEndpoint(bool transferable) const {
        MessagePortValue result(state_->port->transfer(), transferable);
        close();
        return result;
    }

    void bind() const {
        auto error = [listener = state_->error](const Thrown& thrown) {
            if (listener) listener(thrown.toString());
        };
        state_->port->onMessage(currentLoop(), state_->message, std::move(error));
    }

    std::shared_ptr<State> state_;
};

template <class In, class Out>
struct Cloner<MessagePortValue<In, Out>> {
    static MessagePortValue<In, Out> clone(const MessagePortValue<In, Out>& value) {
        return value.receiveTransfer();
    }
};

template <class In, class Out = In>
struct MessageChannelValue {
    MessagePortValue<In, Out> port1;
    MessagePortValue<Out, In> port2;

    MessageChannelValue() : MessageChannelValue(MessageChannel<In, Out>()) {}

private:
    explicit MessageChannelValue(MessageChannel<In, Out> channel)
        : port1(std::move(channel.port1)), port2(std::move(channel.port2)) {}
};

template <class Payload>
class BroadcastChannelValue {
    using Channel = BroadcastChannel<Payload>;
    using Listener = typename Channel::Listener;
    using ErrorListener = std::function<void(const std::string&)>;
    struct State {
        explicit State(std::string name) : channel(std::move(name)) {}
        Channel channel;
        Listener message;
        ErrorListener error;
        bool closed = false;
    };

public:
    BroadcastChannelValue() = default;
    explicit BroadcastChannelValue(std::string name)
        : state_(std::make_shared<State>(std::move(name))) {}

    Undefined postMessage(const Payload& value) const {
        if (valid()) state_->channel.postMessage(value);
        return undefined;
    }

    Undefined onMessage(Listener listener) const {
        requireValid();
        state_->message = std::move(listener);
        bind();
        return undefined;
    }

    Undefined onError(ErrorListener listener) const {
        requireValid();
        state_->error = std::move(listener);
        bind();
        return undefined;
    }

    Undefined close() const {
        if (valid()) {
            state_->channel.close();
            state_->message = {};
            state_->error = {};
            state_->closed = true;
        }
        return undefined;
    }

private:
    bool valid() const { return state_ && !state_->closed; }

    void requireValid() const {
        if (!valid()) throw Thrown::make("BroadcastChannel is closed");
    }

    void bind() const {
        auto error = [listener = state_->error](const Thrown& thrown) {
            if (listener) listener(thrown.toString());
        };
        state_->channel.onMessage(currentLoop(), state_->message, std::move(error));
    }

    std::shared_ptr<State> state_;
};

}  // namespace cp3::runtime
