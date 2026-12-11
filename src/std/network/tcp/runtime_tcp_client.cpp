// =============================================================================
// src/std/network/tcp/runtime_tcp_client.cpp - `std/network` connectTcp.
//
// OWNERSHIP: the std/network family (src/std/network/tcp/**). This TU is
// only selected into a user program when its text mentions "connectTcp("
// (the native.hpp runtimeSourceMarkers), so it defines nothing else. In
// particular detail::tcpClientStart (the actual connection start:
// uv_getaddrinfo for hostnames, uv_ip4_addr/uv_ip6_addr fast paths,
// uv_tcp_connect, the connect-timeout timer; every failure arrives as an
// "error" event whose argument is a cp3 Error object, followed by "close")
// is defined in runtime_tcp_socket.cpp: the TcpSocket(host, port, timeout)
// constructor there calls it unconditionally, and a server-only program
// (createTcpServer, no connectTcp() anywhere) links the socket TU without
// this one, which left tcpClientStart undefined at link time. The socket
// TU's marker is a superset of this TU's, so tcpClientStart always rides
// along. connectTcp here only validates options, creates the impl via
// detail::makeSocketImpl and delegates to detail::tcpClientStart.
// =============================================================================
#include "cp3/std/network/tcp.hpp"

#include <cmath>
#include <memory>
#include <string>

#include "runtime_tcp.hpp"

namespace cp3::runtime::network::tcp {

TcpSocket connectTcp(const TcpConnectOptions& options) {
    if (options.host.empty()) {
        throw Thrown::make("std/network: connectTcp host must not be empty");
    }
    const int port = detail::validatedPort(options.port);
    if (port <= 0) {
        throw Thrown::make("std/network: connectTcp port must be an integer in 1..65535");
    }
    if (!(options.timeout >= 0.0) || !std::isfinite(options.timeout)) {
        throw Thrown::make("std/network: connectTcp timeout must be a non-negative number");
    }
    if (detail::validatedCount(options.maxWriteBuffer, 1099511627776.0) < 0.0) {
        throw Thrown::make("std/network: connectTcp maxWriteBuffer must be a non-negative integer");
    }
    if (detail::validatedCount(options.idleTimeout, 1099511627776.0) < 0.0) {
        throw Thrown::make("std/network: connectTcp idleTimeout must be a non-negative integer");
    }
    auto impl = detail::makeSocketImpl(options.maxWriteBuffer, options.idleTimeout);
    if (impl == nullptr) throw Thrown::make("std/network: could not create the libuv loop");
    impl->connectTimeoutMs = options.timeout;
    detail::tcpClientStart(impl, options.host, port, options.timeout);
    return TcpSocket::adopt(impl);
}

TcpSocket connectTcp(const std::string& host, double port, double timeoutMs) {
    TcpConnectOptions options;
    options.host = host;
    options.port = port;
    options.timeout = timeoutMs;
    return connectTcp(options);
}

}  // namespace cp3::runtime::network::tcp
