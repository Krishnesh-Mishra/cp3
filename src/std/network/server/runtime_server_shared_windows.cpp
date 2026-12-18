#if defined(_WIN32)

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <atomic>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "cp3/std/network.hpp"
#include "cp3/parallel/worker.hpp"
#include "runtime_server_internal.hpp"

namespace cp3::runtime::network::detail {
namespace {

class Socket {
public:
    explicit Socket(SOCKET socket = INVALID_SOCKET) : socket_(socket) {}
    ~Socket() { if (valid()) closesocket(socket_); }
    Socket(Socket&& other) noexcept : socket_(other.release()) {}
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    [[nodiscard]] bool valid() const { return socket_ != INVALID_SOCKET; }
    [[nodiscard]] SOCKET get() const { return socket_; }
    SOCKET release() { return std::exchange(socket_, INVALID_SOCKET); }

private:
    SOCKET socket_;
};

struct Connection {
    Socket socket;
    std::string address;
};

std::string rawAddress(const sockaddr_storage& address) {
    if (address.ss_family == AF_INET) {
        const auto& ipv4 = reinterpret_cast<const sockaddr_in&>(address);
        return {reinterpret_cast<const char*>(&ipv4.sin_addr), 4};
    }
    if (address.ss_family == AF_INET6) {
        const auto& ipv6 = reinterpret_cast<const sockaddr_in6&>(address);
        const char* bytes = reinterpret_cast<const char*>(&ipv6.sin6_addr);
        if (IN6_IS_ADDR_V4MAPPED(&ipv6.sin6_addr)) return {bytes + 12, 4};
        return {bytes, 16};
    }
    return {};
}

Socket openListener(const std::string& host, int port) {
    addrinfo hints{};
    hints.ai_family = host.empty() ? AF_INET6 : AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    const std::string service = std::to_string(port);
    addrinfo* result = nullptr;
    if (getaddrinfo(host.empty() ? nullptr : host.c_str(), service.c_str(),
                    &hints, &result) != 0) return Socket{};
    std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> addresses(result, freeaddrinfo);
    for (const addrinfo* address = result; address; address = address->ai_next) {
        Socket socket(WSASocketW(address->ai_family, SOCK_STREAM, IPPROTO_TCP,
                                 nullptr, 0, WSA_FLAG_OVERLAPPED));
        if (!socket.valid()) continue;
        const int exclusive = 1;
        if (setsockopt(socket.get(), SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                       reinterpret_cast<const char*>(&exclusive), sizeof(exclusive)) != 0) continue;
        if (host.empty()) {
            const int ipv6Only = 0;
            if (setsockopt(socket.get(), IPPROTO_IPV6, IPV6_V6ONLY,
                           reinterpret_cast<const char*>(&ipv6Only), sizeof(ipv6Only)) != 0) continue;
        }
        if (::bind(socket.get(), address->ai_addr, static_cast<int>(address->ai_addrlen)) == 0 &&
            ::listen(socket.get(), SOMAXCONN) == 0) return socket;
    }
    if (host.empty()) return openListener("0.0.0.0", port);
    return Socket{};
}

// Only the acceptor thread enqueues sockets. Adopting a socket and removing
// a destination both run on its Worker loop. Stop also closes unadopted sockets
// if the Worker exits before its queued callback can run.
struct Destination : std::enable_shared_from_this<Destination> {
    explicit Destination(const std::shared_ptr<ServerImpl>& impl)
        : loop(&currentLoop()), app(impl->app), sslApp(impl->sslApp) {}

    void enqueue(Socket socket, std::string address) {
        std::lock_guard lock(mutex);
        if (!active) return;
        const bool needsWake = pending.empty();
        pending.emplace_back(Connection{std::move(socket), std::move(address)});
        if (needsWake) {
            try {
                loop->postFromThread([self = shared_from_this()] { self->adopt(); });
            } catch (...) {
                pending.clear();
                throw;
            }
        }
    }

    void stop() {
        std::lock_guard lock(mutex);
        active = false;
        pending.clear();
    }

    void adopt() {
        std::deque<Connection> ready;
        {
            std::lock_guard lock(mutex);
            ready.swap(pending);
        }
        for (auto& connection : ready) {
            if (sslApp) sslApp->adoptSocket(connection.socket.release(), connection.address);
            else app->adoptSocket(connection.socket.release(), connection.address);
        }
    }

    EventLoop* const loop;
    uWS::App* const app;
    uWS::SSLApp* const sslApp;
    std::mutex mutex;
    std::deque<Connection> pending;
    bool active = true;
};

// Windows SO_REUSEADDR allows duplicate binds without distributing accepts.
// Bind once per host and port and hand each accepted socket to one Worker.
// The acceptor is independent of the first Worker to join the group.
struct Acceptor {
    explicit Acceptor(Socket socket) : listener(std::move(socket)) {}
    ~Acceptor() {
        if (thread.joinable()) {
            stopping.store(true);
            WSASetEvent(wake);
            thread.join();
        }
        if (wake != WSA_INVALID_EVENT) WSACloseEvent(wake);
    }

    bool start() {
        wake = WSACreateEvent();
        if (wake == WSA_INVALID_EVENT || WSAEventSelect(listener.get(), wake, FD_ACCEPT) != 0) {
            return false;
        }
        thread = std::thread([this] { acceptConnections(); });
        return true;
    }

    void acceptConnections() {
        while (WSAWaitForMultipleEvents(1, &wake, FALSE, WSA_INFINITE, FALSE) == WSA_WAIT_EVENT_0 &&
               !stopping.load()) {
            WSANETWORKEVENTS events{};
            if (WSAEnumNetworkEvents(listener.get(), wake, &events) != 0) return;
            while (!stopping.load()) {
                sockaddr_storage address{};
                int length = sizeof(address);
                Socket socket(accept(listener.get(), reinterpret_cast<sockaddr*>(&address), &length));
                if (!socket.valid()) break;
                if (WSAEventSelect(socket.get(), nullptr, 0) != 0) continue;
                std::lock_guard lock(mutex);
                if (destinations.empty()) continue;
                auto& target = destinations[next++ % destinations.size()];
                try {
                    target->enqueue(std::move(socket), rawAddress(address));
                } catch (...) {
                    // Socket ownership stays RAII until adoption on a live loop.
                }
            }
        }
    }

    Socket listener;
    WSAEVENT wake = WSA_INVALID_EVENT;
    std::thread thread;
    std::atomic<bool> stopping{false};
    std::mutex mutex;
    std::vector<std::shared_ptr<Destination>> destinations;
    std::size_t next = 0;
};

using Address = std::pair<std::string, int>;

struct Registry {
    std::mutex mutex;
    std::map<Address, std::unique_ptr<Acceptor>> acceptors;
};

Registry& registry() {
    // Worker exit callbacks can still run during process teardown.
    static auto* value = new Registry();
    return *value;
}

void unregister(const Address& address, const std::shared_ptr<Destination>& destination) {
    auto& listeners = registry();
    std::lock_guard globalLock(listeners.mutex);
    auto entry = listeners.acceptors.find(address);
    if (entry == listeners.acceptors.end()) return;
    bool empty;
    {
        auto& acceptor = *entry->second;
        std::lock_guard lock(acceptor.mutex);
        destination->stop();
        std::erase(acceptor.destinations, destination);
        empty = acceptor.destinations.empty();
    }
    if (empty) listeners.acceptors.erase(entry);
}

}  // namespace

int listenSharedWindows(const std::shared_ptr<ServerImpl>& impl,
                        const std::string& host, int port) {
    auto destination = std::make_shared<Destination>(impl);
    auto& listeners = registry();
    std::lock_guard globalLock(listeners.mutex);
    auto entry = listeners.acceptors.find({host, port});
    std::unique_ptr<Acceptor> created;
    if (entry == listeners.acceptors.end()) {
        auto socket = openListener(host, port);
        if (!socket.valid()) return 0;
        if (port == 0) {
            sockaddr_storage bound{};
            int length = sizeof(bound);
            if (getsockname(socket.get(), reinterpret_cast<sockaddr*>(&bound), &length) != 0) return 0;
            port = bound.ss_family == AF_INET6
                ? ntohs(reinterpret_cast<const sockaddr_in6&>(bound).sin6_port)
                : ntohs(reinterpret_cast<const sockaddr_in&>(bound).sin_port);
        }
        created = std::make_unique<Acceptor>(std::move(socket));
    }

    Address address{host, port};
    auto stop = [address, weak = std::weak_ptr(destination)] {
        if (auto live = weak.lock()) unregister(address, live);
    };
    ::cp3::runtime::detail::workerCleanup->push_back([address, weak = std::weak_ptr(destination)] {
        if (auto live = weak.lock()) {
            unregister(address, live);
            if (live->sslApp) live->sslApp->close();
            else live->app->close();
        }
    });

    if (created) {
        created->destinations.push_back(destination);
        if (!created->start()) return 0;
        listeners.acceptors.emplace(address, std::move(created));
    } else {
        auto& acceptor = *entry->second;
        std::lock_guard lock(acceptor.mutex);
        if (std::ranges::any_of(acceptor.destinations, [&](const auto& existing) {
                return existing->loop == destination->loop ||
                       (existing->sslApp != nullptr) != impl->ssl;
            })) return 0;
        acceptor.destinations.push_back(destination);
    }
    impl->stopSharedListener = std::move(stop);
    return port;
}

}  // namespace cp3::runtime::network::detail

#endif
