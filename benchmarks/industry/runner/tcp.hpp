#pragma once
// The industry socket workloads share TCP semantics. This file only adapts
// the OS socket handle, polling, and cleanup APIs.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
using SocketPoll = WSAPOLLFD;
inline constexpr auto invalid_socket = INVALID_SOCKET;
struct SocketRuntime {
    SocketRuntime() { WSADATA data{}; if (WSAStartup(MAKEWORD(2,2),&data)) throw "WSAStartup failed"; }
    ~SocketRuntime() { WSACleanup(); }
};
inline void socket_close(SocketHandle fd) { closesocket(fd); }
inline void socket_nonblocking(SocketHandle fd) { u_long on=1; ioctlsocket(fd,FIONBIO,&on); }
inline bool socket_would_block() { return WSAGetLastError()==WSAEWOULDBLOCK; }
inline bool socket_interrupted() { return WSAGetLastError()==WSAEINTR; }
inline int socket_poll(SocketPoll* rows, size_t count) { return WSAPoll(rows,static_cast<ULONG>(count),-1); }
inline int socket_reuse(SocketHandle fd) { int yes=1;return setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,reinterpret_cast<const char*>(&yes),sizeof(yes)); }
inline int socket_send(SocketHandle fd,const char* data,size_t size) { return send(fd,data,static_cast<int>(size),0); }
inline int socket_receive(SocketHandle fd,char* data,size_t size) { return recv(fd,data,static_cast<int>(size),0); }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
using SocketPoll = pollfd;
inline constexpr auto invalid_socket = -1;
struct SocketRuntime {};
inline void socket_close(SocketHandle fd) { close(fd); }
inline void socket_nonblocking(SocketHandle fd) { fcntl(fd,F_SETFL,fcntl(fd,F_GETFL)|O_NONBLOCK); }
inline bool socket_would_block() { return errno==EAGAIN||errno==EWOULDBLOCK; }
inline bool socket_interrupted() { return errno==EINTR; }
inline int socket_poll(SocketPoll* rows,size_t count) { return poll(rows,count,-1); }
inline int socket_reuse(SocketHandle fd) { int yes=1;return setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof(yes)); }
inline auto socket_send(SocketHandle fd,const char* data,size_t size) { return send(fd,data,size,MSG_NOSIGNAL); }
inline auto socket_receive(SocketHandle fd,char* data,size_t size) { return recv(fd,data,size,0); }
#endif
