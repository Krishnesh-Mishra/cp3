#include <latch>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "cp3/parallel/message_port.hpp"
#include "harness.hpp"

using namespace cp3::runtime;

namespace {

void testTransferAndFifo() {
    EventLoop oldLoop;
    MessageChannel<int, std::string> channel;
    int oldDeliveries = 0;
    channel.port1.onMessage(oldLoop, [&](int) { ++oldDeliveries; });
    CP3_CHECK(channel.port2.postMessage(1));
    auto receiver = channel.port1.transfer();
    CP3_CHECK(!channel.port1.postMessage("detached"));
    oldLoop.runOnce();

    std::vector<int> received;
    std::latch bound(1);
    std::latch sent(1);
    std::thread recipient([port = std::move(receiver), &received, &bound, &sent]() mutable {
        EventLoop loop;
        port.onMessage(loop, [&](int value) {
            received.push_back(value);
            if (value == 3) port.postMessage("done");
        });
        bound.count_down();
        sent.wait();
        loop.runOnce();
        port.close();
    });

    EventLoop replyLoop;
    std::string reply;
    channel.port2.onMessage(replyLoop, [&](const std::string& value) { reply = value; });
    bound.wait();
    CP3_CHECK(channel.port2.postMessage(2));
    CP3_CHECK(channel.port2.postMessage(3));
    sent.count_down();
    recipient.join();
    replyLoop.runOnce();
    CP3_CHECK_EQ(oldDeliveries, 0);
    CP3_CHECK_EQ(received, (std::vector<int>{1, 2, 3}));
    CP3_CHECK_EQ(reply, "done");
    CP3_CHECK(!channel.port2.postMessage(4));
}

void testErrorsAndClose() {
    EventLoop loop;
    MessageChannel<int> channel;
    int delivered = 0;
    int errors = 0;
    channel.port1.onMessage(loop, [&](int value) {
        if (value == 1) throw std::runtime_error("listener failed");
        delivered = value;
    }, [&](const Thrown&) { ++errors; });
    channel.port2.postMessage(1);
    channel.port2.postMessage(2);
    loop.runOnce();
    CP3_CHECK_EQ(delivered, 2);
    CP3_CHECK_EQ(errors, 1);
    channel.port2.postMessage(3);
    channel.port1.close();
    channel.port1.close();
    loop.runOnce();
    CP3_CHECK_EQ(delivered, 2);
}

void testRecipientLoopTeardown() {
    MessageChannel<int> channel;
    int delivered = 0;
    {
        EventLoop loop;
        channel.port1.onMessage(loop, [&](int) { ++delivered; });
        channel.port2.postMessage(1);
    }
    channel.port2.postMessage(2);
    CP3_CHECK_EQ(delivered, 0);
    auto port = channel.port1.transfer();
    EventLoop loop;
    std::vector<int> received;
    port.onMessage(loop, [&](int value) { received.push_back(value); });
    loop.runOnce();
    CP3_CHECK_EQ(received, (std::vector<int>{1, 2}));
}

void testBroadcastIsolation() {
    EventLoop loop;
    BroadcastChannel<Ref<int>> sender("same");
    BroadcastChannel<Ref<int>> first("same");
    BroadcastChannel<Ref<int>> second("same");
    BroadcastChannel<Ref<int>> unrelated("another");
    std::vector<int> firstValues;
    std::vector<int> secondValues;
    int unexpected = 0;
    sender.onMessage(loop, [&](const Ref<int>&) { ++unexpected; });
    unrelated.onMessage(loop, [&](const Ref<int>&) { ++unexpected; });
    first.onMessage(loop, [&](const Ref<int>& value) {
        firstValues.push_back(*value);
        *value = -1;
    });
    second.onMessage(loop, [&](const Ref<int>& value) { secondValues.push_back(*value); });
    auto value = makeRef<int>(1);
    sender.postMessage(value);
    *value = 2;
    sender.postMessage(value);
    loop.runOnce();
    first.close();
    *value = 3;
    sender.postMessage(value);
    loop.runOnce();
    CP3_CHECK_EQ(firstValues, (std::vector<int>{1, 2}));
    CP3_CHECK_EQ(secondValues, (std::vector<int>{1, 2, 3}));
    CP3_CHECK_EQ(*value, 3);
    CP3_CHECK_EQ(unexpected, 0);
}

}  // namespace

int main() {
    testTransferAndFifo();
    testErrorsAndClose();
    testRecipientLoopTeardown();
    testBroadcastIsolation();
    return cp3test::summary("message_port_test");
}
