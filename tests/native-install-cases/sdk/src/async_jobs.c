#include "native_cases/async_jobs.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

/* ------------------------------------------------------------------ */
/* Socket-pair jobs                                                    */
/* ------------------------------------------------------------------ */

struct FixtureJob {
    int fd;
    int peer;
    int total;
    int stage;
    int fail_mode;
    int never_ready;
};

#ifdef _WIN32
static int fixture_ensure_winsock(void) {
    static int initialized;
    WSADATA data;
    if (initialized) return 1;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return 0;
    initialized = 1;
    return 1;
}

static int fixture_make_pair(int *out_fd, int *out_peer) {
    struct sockaddr_in address;
    SOCKET listener;
    SOCKET client;
    SOCKET server;
    int length;
    if (!fixture_ensure_winsock()) return 0;
    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) return 0;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(listener, 1) != 0) {
        closesocket(listener);
        return 0;
    }
    length = (int)sizeof(address);
    if (getsockname(listener, (struct sockaddr *)&address, &length) != 0) {
        closesocket(listener);
        return 0;
    }
    client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (client == INVALID_SOCKET ||
        connect(client, (struct sockaddr *)&address, sizeof(address)) != 0) {
        if (client != INVALID_SOCKET) closesocket(client);
        closesocket(listener);
        return 0;
    }
    server = accept(listener, 0, 0);
    closesocket(listener);
    if (server == INVALID_SOCKET) {
        closesocket(client);
        return 0;
    }
    *out_fd = (int)(intptr_t)client;
    *out_peer = (int)(intptr_t)server;
    return 1;
}
#else
static int fixture_make_pair(int *out_fd, int *out_peer) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0) return 0;
    *out_fd = pair[0];
    *out_peer = pair[1];
    return 1;
}
#endif

static void fixture_close_fd(int fd) {
#ifdef _WIN32
    closesocket((SOCKET)(intptr_t)fd);
#else
    close(fd);
#endif
}

static void fixture_write_readiness_byte(int peer) {
#ifdef _WIN32
    const char byte = 'x';
    (void)send((SOCKET)(intptr_t)peer, &byte, 1, 0);
#else
    const char byte = 'x';
    ssize_t written = write(peer, &byte, 1);
    (void)written;
#endif
}

static long long fixture_create_job(int total, int fail_mode, int never_ready) {
    struct FixtureJob *job = (struct FixtureJob *)calloc(1, sizeof(*job));
    if (!job) return 0;
    job->total = total;
    job->fail_mode = fail_mode;
    job->never_ready = never_ready;
    if (!fixture_make_pair(&job->fd, &job->peer)) {
        free(job);
        return 0;
    }
    if (!never_ready) fixture_write_readiness_byte(job->peer);
    return (long long)(intptr_t)job;
}

static struct FixtureJob *fixture_job(long long handle) {
    return (struct FixtureJob *)(intptr_t)handle;
}

long long fixture_job_start(int total, int fail_mode) {
    return fixture_create_job(total, fail_mode, 0);
}

int fixture_job_socket(long long handle) {
    struct FixtureJob *job = fixture_job(handle);
    return job ? job->fd : -1;
}

int fixture_job_poll_custom(long long handle) {
    struct FixtureJob *job = fixture_job(handle);
    if (!job) return -1;
    if (job->never_ready) return 10;
    if (job->fail_mode == 2) return -9;
    if (job->stage < job->total) {
        ++job->stage;
        return 10;
    }
    return 200;
}

int fixture_job_poll_default(long long handle) {
    struct FixtureJob *job = fixture_job(handle);
    if (!job) return -1;
    if (job->never_ready) return 1;
    if (job->fail_mode == 2) return -1;
    if (job->stage < job->total) {
        ++job->stage;
        return 1;
    }
    return 0;
}

void fixture_job_close(long long handle) {
    struct FixtureJob *job = fixture_job(handle);
    if (!job) return;
    fixture_close_fd(job->fd);
    fixture_close_fd(job->peer);
    free(job);
}

long long fixture_never_start(void) {
    return fixture_create_job(0, 0, 1);
}

int fixture_never_socket(long long handle) {
    return fixture_job_socket(handle);
}

int fixture_never_poll_custom(long long handle) {
    return fixture_job_poll_custom(handle);
}

int fixture_never_poll_default(long long handle) {
    return fixture_job_poll_default(handle);
}

void fixture_never_close(long long handle) {
    /* Same allocation layout as a regular job. */
    fixture_job_close(handle);
}

/* ------------------------------------------------------------------ */
/* Blocking work                                                       */
/* ------------------------------------------------------------------ */

int fixture_blocking_sum(int n) {
    long long total = 0;
    int i;
    if (n <= 0) return -1;
    for (i = 0; i < n; ++i) total += i;
    return (int)total;
}

static _Atomic int fixture_blocking_current;
static _Atomic int fixture_blocking_peak;
static _Atomic int fixture_blocking_runs;

int fixture_blocking_delay_ms(int ms) {
    int now;
    int seen;
    if (ms < 0) ms = 0;
    if (ms > 60000) ms = 60000;
    now = atomic_fetch_add(&fixture_blocking_current, 1) + 1;
    atomic_fetch_add(&fixture_blocking_runs, 1);
    seen = atomic_load(&fixture_blocking_peak);
    while (now > seen &&
           !atomic_compare_exchange_weak(&fixture_blocking_peak, &seen, now)) {
    }
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    {
        struct timespec delay;
        delay.tv_sec = ms / 1000;
        delay.tv_nsec = (long)(ms % 1000) * 1000000L;
        (void)nanosleep(&delay, 0);
    }
#endif
    atomic_fetch_add(&fixture_blocking_current, -1);
    return ms;
}

int fixture_blocking_peak_concurrency(void) {
    return atomic_load(&fixture_blocking_peak);
}

int fixture_blocking_run_count(void) {
    return atomic_load(&fixture_blocking_runs);
}

void fixture_blocking_reset_concurrency(void) {
    atomic_store(&fixture_blocking_current, 0);
    atomic_store(&fixture_blocking_peak, 0);
    atomic_store(&fixture_blocking_runs, 0);
}

/* ------------------------------------------------------------------ */
/* Queued-callback job (mirrors queued_callbacks.c)                    */
/* ------------------------------------------------------------------ */

static FixtureAsyncHandler registered_async_handler;
static void *registered_async_context;
static int async_stops;

void fixture_async_start(FixtureAsyncHandler handler, void *context) {
    registered_async_handler = handler;
    registered_async_context = context;
}

void fixture_async_stop(void *context) {
    ++async_stops;
    if (registered_async_context == context) {
        registered_async_handler = 0;
        registered_async_context = 0;
    }
}

struct FixtureAsyncWork {
    FixtureAsyncHandler handler;
    void *context;
    int value;
};

#ifdef _WIN32
static DWORD WINAPI fixture_async_notify(void *argument) {
    const struct FixtureAsyncWork *work = argument;
    work->handler(work->value, work->context);
    return 0;
}
#else
static void *fixture_async_notify(void *argument) {
    const struct FixtureAsyncWork *work = argument;
    work->handler(work->value, work->context);
    return 0;
}
#endif

int fixture_async_emit_from_thread(int value) {
    struct FixtureAsyncWork work;
    if (!registered_async_handler) return 0;
    work.handler = registered_async_handler;
    work.context = registered_async_context;
    work.value = value;
#ifdef _WIN32
    {
        HANDLE thread = CreateThread(0, 0, &fixture_async_notify, &work, 0, 0);
        if (!thread) return -1;
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
#else
    {
        pthread_t thread;
        if (pthread_create(&thread, 0, &fixture_async_notify, &work)) return -1;
        pthread_join(thread, 0);
    }
#endif
    return 1;
}

int fixture_async_stop_count(void) {
    return async_stops;
}
