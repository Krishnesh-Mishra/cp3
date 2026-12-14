// =============================================================================
// cp3/src/std/io/runtime.cpp - `std/io` reactor primitives.
//
// OWNERSHIP: the std/io family (src/std/io/**). Selected only when a program
// imports "std/io" (src/std/io/native.hpp).
//
// One fd state per descriptor, on the shared per-thread libuv loop
// (cp3/async/uv_loop.hpp). Several waiters may share one descriptor: a single
// uv_poll handle subscribes to the union of their directions and settles each
// waiter when its direction is ready. Every waiter retains the runtime loop,
// so the program does not exit while a wait is pending. A handle whose
// waiters all settled cleanly is stopped and pooled (bounded) for the next
// wait on the same descriptor instead of being closed and recreated -
// `pollUntilDone` re-waits the same fd every iteration; handles that ended
// in error, hangup or a closed descriptor are still closed, never pooled.
// =============================================================================
#include "cp3/std/io.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <winsock2.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

#include <uv.h>

#include "cp3/async/uv_loop.hpp"

namespace cp3::runtime::io {
namespace {

struct Waiter {
    bool read = false;
    Promise<void> promise;
};

struct FdState {
    uv_poll_t poll{};
    std::uintptr_t fd = 0;
    std::vector<Waiter> waiters;
    // Live waiter counts per direction, so startPoll computes the subscribed
    // union in O(1) instead of scanning every waiter on every wait. Kept in
    // step at the only three places waiters enter/leave: waitFd (increment),
    // onPoll (recount of the remaining waiters). rejectAll closes the state.
    std::size_t readWaiters = 0;
    std::size_t writeWaiters = 0;
    int events = 0;
    bool started = false;
    bool closing = false;
};

// Stopped handles awaiting reuse by a later wait on the same descriptor.
// Bounded so a program that waits on very many distinct descriptors over its
// lifetime does not retain them all; the oldest are closed past the cap.
inline constexpr std::size_t kMaxIdleStates = 16;

std::vector<FdState*>& idlePool() {
    // Leaked thread-local, same as states(): no destructor at thread teardown.
    static thread_local auto* pool = new std::vector<FdState*>();
    return *pool;
}

FdState* takeIdle(std::uintptr_t fd) {
    std::vector<FdState*>& pool = idlePool();
    for (auto it = pool.begin(); it != pool.end(); ++it) {
        if ((*it)->fd == fd) {
            FdState* state = *it;
            pool.erase(it);
            return state;
        }
    }
    return nullptr;
}

std::unordered_map<std::uintptr_t, FdState*>& states() {
    // Thread-local: each thread owns one EventLoop and one libuv loop. The map
    // is intentionally leaked for the same reason as `currentLoop()`: its
    // destructor must not run during thread teardown.
    static thread_local auto* table =
        new std::unordered_map<std::uintptr_t, FdState*>();
    return *table;
}

// A closed descriptor does not reliably wake every poller (notably IOCP and
// epoll), so one shared timer checks the registered descriptors while any wait
// is pending. This is one timer for all waiters, never one per descriptor.
thread_local EventLoop::TimerId watcherId = 0;
thread_local bool watcherActive = false;

void checkClosedFds();

bool fdIsOpen(std::uintptr_t fd) {
#if defined(_WIN32)
    int type = 0;
    int length = sizeof(type);
    if (getsockopt(static_cast<SOCKET>(fd), SOL_SOCKET, SO_TYPE,
                   reinterpret_cast<char*>(&type), &length) == 0) {
        return true;
    }
    return WSAGetLastError() != WSAENOTSOCK;
#else
    errno = 0;
    if (fcntl(static_cast<int>(fd), F_GETFD) != -1) return true;
    return errno != EBADF;
#endif
}

void ensureWatcher() {
    if (watcherActive) return;
    watcherActive = true;
    watcherId = currentLoop().addTimer(100, checkClosedFds);
}

void stopWatcher() {
    if (!watcherActive) return;
    currentLoop().cancelTimer(watcherId);
    watcherActive = false;
    watcherId = 0;
}

void rejectAll(FdState* state, std::string message);

void checkClosedFds() {
    watcherActive = false;
    watcherId = 0;
    if (states().empty()) return;

    std::vector<FdState*> closed;
    for (const auto& entry : states()) {
        if (!fdIsOpen(entry.first)) closed.push_back(entry.second);
    }
    for (FdState* state : closed) {
        rejectAll(state, "std/io: fd closed while waiting");
    }

    // Re-arm only if no timer was armed meanwhile (a wait registered from a
    // rejection continuation would have armed one via ensureWatcher).
    if (!watcherActive && !states().empty()) {
        watcherActive = true;
        watcherId = currentLoop().addTimer(100, checkClosedFds);
    }
}

bool parseFd(double value, std::uintptr_t& out) {
    if (!(value >= 0.0) || value > 9007199254740991.0) return false;
    if (std::trunc(value) != value) return false;
    out = static_cast<std::uintptr_t>(value);
    return true;
}

void closeState(FdState* state) {
    if (state->closing) return;
    state->closing = true;
    const auto it = states().find(state->fd);
    if (it != states().end() && it->second == state) states().erase(it);
    uv_poll_stop(&state->poll);
    uv_close(reinterpret_cast<uv_handle_t*>(&state->poll), [](uv_handle_t* handle) {
        delete static_cast<FdState*>(handle->data);
    });
    if (states().empty()) stopWatcher();
}

// All waiters settled cleanly: stop polling and pool the handle for the next
// wait on this fd (removed from the active map, so the closed-fd scan and
// the watcher lifetime are governed by active waits exactly as before).
void idleState(FdState* state) {
    state->readWaiters = 0;
    state->writeWaiters = 0;
    const auto it = states().find(state->fd);
    if (it != states().end() && it->second == state) states().erase(it);
    uv_poll_stop(&state->poll);
    state->started = false;
    state->events = 0;
    std::vector<FdState*>& pool = idlePool();
    pool.push_back(state);
    while (pool.size() > kMaxIdleStates) {
        FdState* evict = pool.front();
        pool.erase(pool.begin());
        closeState(evict);
    }
    if (states().empty()) stopWatcher();
}

void rejectAll(FdState* state, std::string message) {
    std::vector<Waiter> waiters = std::move(state->waiters);
    state->waiters.clear();
    state->readWaiters = 0;
    state->writeWaiters = 0;
    // Box the reason once: Thrown copies share the box (cp3/core/error.hpp),
    // so N waiters pay one string/box allocation instead of N.
    Thrown reason = Thrown::make(message);
    for (Waiter& waiter : waiters) {
        currentLoop().releaseExternal();
        waiter.promise.rejectWith(reason);
    }
    closeState(state);
}

void onPoll(uv_poll_t* handle, int status, int events);

void startPoll(FdState* state) {
    if (state->closing) return;
    int events = (state->readWaiters > 0 ? UV_READABLE : 0) |
                 (state->writeWaiters > 0 ? UV_WRITABLE : 0);
    if (events == 0 && !state->waiters.empty()) {
        // Counts disagreed with the waiter list; recount rather than drop
        // live waiters (the events==0 close below is for no waiters at all).
        for (const Waiter& waiter : state->waiters) {
            events |= waiter.read ? UV_READABLE : UV_WRITABLE;
        }
    }
    if (events == 0) {
        closeState(state);
        return;
    }
    if (state->started && events == state->events) return;
    const int rc = uv_poll_start(&state->poll, events, onPoll);
    if (rc != 0) {
        rejectAll(state, std::string("std/io: could not poll fd: ") + uv_strerror(rc));
        return;
    }
    state->started = true;
    state->events = events;
}

void onPoll(uv_poll_t* handle, int status, int events) {
    FdState* state = static_cast<FdState*>(handle->data);
    if (state == nullptr || state->closing) return;
    // Pooled (idle) handles have no waiters; a completion queued before the
    // stop that pooled this handle must not settle or re-pool anything.
    if (state->waiters.empty()) return;

    if (status < 0) {
        rejectAll(state, std::string("std/io: fd poll failed: ") + uv_strerror(status));
        return;
    }
    if ((events & UV_DISCONNECT) != 0) {
        rejectAll(state, "std/io: fd hung up while waiting");
        return;
    }

    // Fast path, the dominant case (pollUntilDone waits one waiter at a
    // time): settle without any vector allocation. A miss leaves the
    // subscription untouched, exactly as startPoll's early return did.
    if (state->waiters.size() == 1) {
        Waiter& only = state->waiters.front();
        const bool hit = only.read ? (events & UV_READABLE) != 0
                                   : (events & UV_WRITABLE) != 0;
        if (!hit) {
            if (!state->started) startPoll(state);
            return;
        }
        Waiter waiter = std::move(only);
        state->waiters.clear();
        state->readWaiters = 0;
        state->writeWaiters = 0;
        currentLoop().releaseExternal();
        waiter.promise.fulfill();
        idleState(state);
        return;
    }

    // Partition before settling anyone, as before: remaining waiters (in
    // registration order) are back in place before the first fulfilment,
    // and ready waiters settle in registration order. Stealing the vector
    // avoids the second partition buffer; the stolen capacity is restored
    // when every waiter settled so a pooled handle keeps its buffer.
    std::vector<Waiter> all = std::move(state->waiters);
    state->waiters.clear();
    std::vector<Waiter> ready;
    state->readWaiters = 0;
    state->writeWaiters = 0;
    for (Waiter& waiter : all) {
        const bool hit = waiter.read ? (events & UV_READABLE) != 0
                                     : (events & UV_WRITABLE) != 0;
        if (hit) {
            ready.push_back(std::move(waiter));
        } else {
            if (waiter.read) {
                ++state->readWaiters;
            } else {
                ++state->writeWaiters;
            }
            state->waiters.push_back(std::move(waiter));
        }
    }

    for (Waiter& waiter : ready) {
        currentLoop().releaseExternal();
        waiter.promise.fulfill();
    }

    if (state->waiters.empty()) {
        state->waiters = std::move(all);
        state->waiters.clear();
        idleState(state);
    } else {
        startPoll(state);
    }
}

Promise<void> waitFd(double fdNumber, bool read) {
    std::uintptr_t fd = 0;
    if (!parseFd(fdNumber, fd)) {
        return Promise<void>::reject(Thrown::make(std::string("std/io: invalid fd")));
    }

    uv::ensureLoop();
    void* loop = uv::loopHandle();
    if (loop == nullptr) {
        return Promise<void>::reject(
            Thrown::make(std::string("std/io: libuv loop is unavailable")));
    }

    // One map lookup whether the fd is already active (the found state) or
    // new (inserted first, filled in below; erased again if init fails).
    const auto [it, inserted] = states().try_emplace(fd, nullptr);
    FdState* state = it->second;

    if (inserted) {
        state = takeIdle(fd);
#if defined(_WIN32)
        // uv_poll_init_socket validates the socket; a pooled handle skips
        // that validation, so re-check here and fall back to a fresh init
        // (with its exact error) when the descriptor is no longer a socket.
        if (state != nullptr && !fdIsOpen(fd)) {
            closeState(state);
            state = nullptr;
        }
#endif
        if (state == nullptr) {
            state = new FdState;
            state->fd = fd;
            int rc = 0;
#if defined(_WIN32)
            rc = uv_poll_init_socket(static_cast<uv_loop_t*>(loop), &state->poll,
                                     static_cast<uv_os_sock_t>(fd));
#else
            rc = uv_poll_init(static_cast<uv_loop_t*>(loop), &state->poll,
                              static_cast<int>(fd));
#endif
            if (rc != 0) {
                delete state;
                states().erase(it);
                return Promise<void>::reject(
                    Thrown::make(std::string("std/io: invalid fd: ") + uv_strerror(rc)));
            }
            state->poll.data = state;
        }
        it->second = state;
    }

    Promise<void> promise = Promise<void>::pending();
    state->waiters.push_back(Waiter{read, promise});
    if (read) {
        ++state->readWaiters;
    } else {
        ++state->writeWaiters;
    }
    currentLoop().retainExternal();
    ensureWatcher();
    startPoll(state);
    return promise;
}

}  // namespace

Promise<void> waitReadable(double fd) { return waitFd(fd, true); }
Promise<void> waitWritable(double fd) { return waitFd(fd, false); }

Promise<void> pollUntilDone(std::function<double()> getSocket,
                            std::function<double()> checkProgress) {
    while (true) {
        const double state = checkProgress();
        if (state == POLL_DONE) co_return;
        if (state == POLL_FAILED) {
            throw Thrown::make(std::string("std/io: pollUntilDone failed"));
        }
        if (state == POLL_READING) {
            co_await awaitValue(waitReadable(getSocket()));
            continue;
        }
        if (state == POLL_WRITING) {
            co_await awaitValue(waitWritable(getSocket()));
            continue;
        }
        throw Thrown::make(
            std::string("std/io: pollUntilDone returned an unknown state"));
    }
}

}  // namespace cp3::runtime::io
