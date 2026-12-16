// =============================================================================
// src/std/process/runtime.cpp - argv store + the exec/spawn orchestration.
//
// OWNERSHIP: the std/process family (src/std/process/**). Compiled as a
// runtime TU by the process native row whenever a program imports
// "std/process" (src/std/process/native.hpp). The inline surface (exit, the
// environment map, stdout/stderr streams) stays in cp3/std/process.hpp; this
// unit owns what needs threading and OS handles.
//
// Threading model (D71: one event loop per thread, never a second loop):
//
//   * launch happens on the calling thread, so `spawn` can throw
//     synchronously and `exec` can reject a command that cannot start;
//   * two reader threads pump the child's stdout/stderr (they POST loop
//     tasks, they never touch the loop directly); chunks are posted
//     unconditionally and the handler list is snapshotted at delivery
//     time on the loop thread, so a listener registered after the child
//     produced output (but before the posted task runs) still receives
//     it, and a spawn with no listeners still drains its pipes;
//   * the stdout reader doubles as the waiter: after stdout EOF it waits
//     for the child, joins the stderr reader, closes the child and posts
//     the final "exit" event (there is no separate waiter thread);
//   * `retainExternal` before the threads start and `releaseExternal` inside
//     the final posted task keep `run()` alive until every event is
//     delivered, exactly like the `worker` builtin (cp3/parallel/worker.hpp).
// =============================================================================
#include "cp3/std/process.hpp"

#include "child.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <uv.h>

// Console/terminal probes for the stdio streams and `stdin.setRawMode`
// (Windows: <windows.h> also arrives via <uv.h>; including it explicitly
// keeps these declarations obvious. POSIX: termios + ioctl winsize).
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace cp3::runtime::process {

// The listener table plus the platform child of one live spawn. Defined at
// namespace scope (not in the anonymous namespace below) because SpawnHandle's
// pimpl members live in this namespace and the header only forward-declares
// it. Registration and write/kill may come from the caller thread while the
// loop thread delivers events, so both are mutex-guarded; `closed` marks "the
// child is gone" so late writes/kills are no-ops instead of use-after-close.
struct SpawnState {
    std::mutex mutex;
    std::vector<std::function<void(const std::string&)>> data;
    std::vector<std::function<void(const std::string&)>> error;
    std::vector<std::function<void(std::int32_t)>> exits;
    detail::ChildProcess child;
    bool closed = false;
    // `wait()` settlement: the exit code is recorded under the mutex by
    // `waitAndPost` before the waiters are moved out and fulfilled inside
    // the posted exit task; a `wait()` that arrives after that resolves
    // immediately from `exited`/`exitCode`.
    bool exited = false;
    std::int32_t exitCode = 0;
    std::vector<Promise<std::int32_t>> waiters;
    // `closeStdin()` was called: later writes are no-ops even though the
    // child may still be alive.
    bool stdinClosed = false;
    // Join handle for the stderr reader. Assigned by `startSpawn` on the
    // calling thread before the stdout thread is created (thread creation
    // synchronizes-with the new thread's start, so the assignment
    // happens-before the stdout reader reads it), then touched only by
    // the stdout reader, which joins it after stdout EOF + `waitChild`.
    // The stdout reader itself is detached by `startSpawn` and is never
    // stored here: a finished-but-unjoined `std::thread` member would
    // terminate the process when this state is eventually destroyed.
    std::thread errThread;
};

namespace {

std::vector<std::string>& argvStore() {
    static std::vector<std::string> store;
    return store;
}

void deliverChunk(SpawnState& state, bool fromStderr, const std::string& chunk) {
    std::vector<std::function<void(const std::string&)>> handlers;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        handlers = fromStderr ? state.error : state.data;
    }
    for (auto& handler : handlers) handler(chunk);
}

void deliverExit(SpawnState& state, std::int32_t code) {
    std::vector<std::function<void(std::int32_t)>> handlers;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        handlers = state.exits;
    }
    for (auto& handler : handlers) handler(code);
}

// Pipe read size for the spawn/exec reader threads: a heap buffer (never
// a stack array this large), sized to the platform pipe capacity. A read
// still returns only the bytes currently available, so interactive
// (line-at-a-time) output is delivered with the same latency as a small
// buffer; bulk output just needs fewer syscalls. The buffer is a local
// per reader-thread invocation: these threads are short-lived (one pair
// per spawn), so a `thread_local` buffer would be allocated and freed on
// the same cadence, only with a less obvious lifetime.
constexpr std::size_t kPumpBufferSize = 64 * 1024;

/// Pump one pipe to EOF, posting every chunk as a loop task. Runs on a
/// reader thread; `fromStderr` selects the pipe and the event name.
/// Posting is unconditional (never skipped when no listener is currently
/// registered): delivery snapshots the handler list later, on the loop
/// thread. May throw (allocation); callers on reader threads catch.
void pumpChunks(const std::shared_ptr<SpawnState>& state, EventLoop& loop,
                bool fromStderr) {
    std::vector<char> buffer(kPumpBufferSize);
    std::size_t got = 0;
    while (detail::readChunk(state->child, fromStderr, buffer.data(),
                             buffer.size(), got)) {
        // The chunk string is constructed directly in the capture (one
        // allocation, moved into the task) instead of copying a local.
        loop.postFromThread(
            [state, fromStderr, chunk = std::string(buffer.data(), got)]() {
                deliverChunk(*state, fromStderr, chunk);
            });
    }
}

/// Stderr reader entry point: pump to EOF/error, then leave quietly. The
/// stdout reader joins this thread and is responsible for posting "exit",
/// so an exception here (allocation failure while posting a chunk) must
/// not escape the thread - it would terminate the process and the join
/// (and therefore the exit delivery) would never happen.
void pumpStderr(const std::shared_ptr<SpawnState>& state, EventLoop& loop) {
    try {
        pumpChunks(state, loop, true);
    } catch (...) {
    }
}

/// Wait for the child, join the stderr reader, then post "exit" (and
/// release the loop's external-work hold from inside that task, so the
/// loop cannot drain between the post and its delivery). Runs on the
/// stdout reader thread after stdout EOF/error (see `pumpStdoutAndWait`):
/// stdout EOF means the child closed (or died and thereby closed) its
/// stdout write end, and if the child is still running this thread simply
/// blocks in `waitChild` while the stderr reader keeps pumping - the
/// same concurrency the former dedicated waiter thread provided. Joining
/// the stderr reader before posting "exit" preserves the ordering
/// guarantee that every chunk task is queued ahead of the exit task.
void waitAndPost(const std::shared_ptr<SpawnState>& state, EventLoop& loop) {
    try {
        detail::waitChild(state->child);
    } catch (...) {
        // `waitChild` is two OS calls with no allocation and does not
        // throw in practice; never let it skip the join/post below.
    }
    if (state->errThread.joinable()) {
        try {
            state->errThread.join();
        } catch (...) {
        }
    }
    const std::int32_t code = detail::childExitCode(state->child);
    std::vector<Promise<std::int32_t>> waiters;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        detail::closeChild(state->child);
        state->closed = true;
        // Recorded under the mutex BEFORE the waiters move out: a `wait()`
        // racing this block either lands in the moved-out list or observes
        // `exited` and resolves immediately - never neither.
        state->exited = true;
        state->exitCode = code;
        waiters = std::move(state->waiters);
        state->waiters.clear();
    }
    try {
        loop.postFromThread([state, code, waiters = std::move(waiters),
                             &loop]() mutable {
            deliverExit(*state, code);
            // `wait()` promises settle on the loop thread, with the exit
            // event, exactly like every other spawn settlement.
            for (auto& waiter : waiters) waiter.fulfill(code);
            loop.releaseExternal();
        });
    } catch (...) {
        // The exit task was dropped (allocation failure while posting);
        // release directly so `run()` is not held open forever by a
        // retain whose matching release will never be delivered.
        loop.releaseExternal();
    }
}

/// Stdout reader entry point and, folded into it, the waiter: pump stdout
/// to EOF/error, then wait + join + post "exit". A throwing stdout pump
/// (allocation failure while building/posting a chunk) still falls
/// through to `waitAndPost`, so the exit event is posted exactly as on
/// the EOF path; only the chunk(s) after the failure point are lost.
void pumpStdoutAndWait(const std::shared_ptr<SpawnState>& state,
                       EventLoop& loop) {
    try {
        pumpChunks(state, loop, false);
    } catch (...) {
    }
    waitAndPost(state, loop);
}

/// The merged child environment: the `process.env` Map contents with the
/// `options.env` overlay applied (an empty-string overlay value DELETES the
/// variable). Empty values never reach the child - the house rule that a
/// present-but-empty variable counts as unset (see `envMap`'s seeding) -
/// so even a Map that gained an empty entry via `process.env.set` cannot
/// smuggle one in. Sorted by name (std::map) for a deterministic block.
std::vector<std::pair<std::string, std::string>> mergedEnvEntries(
    const SpawnOptions& options) {
    std::map<std::string, std::string> merged;
    if (auto base = envMap()) {
        if (const auto entries = base->entries()) {
            for (const auto& [key, value] : *entries) {
                if (!value.empty()) merged[key] = value;
            }
        }
    }
    if (options.env) {
        if (const auto entries = options.env->entries()) {
            for (const auto& [key, value] : *entries) {
                if (value.empty()) {
                    merged.erase(key);
                } else {
                    merged[key] = value;
                }
            }
        }
    }
    std::vector<std::pair<std::string, std::string>> out;
    out.reserve(merged.size());
    for (auto& [key, value] : merged) out.emplace_back(key, value);
    return out;
}

detail::LaunchOptions launchOptionsFor(const SpawnOptions& options) {
    detail::LaunchOptions launch;
    launch.hasEnv = true;  // always the merged block (see mergedEnvEntries)
    launch.env = mergedEnvEntries(options);
    if (options.cwd) {
        launch.hasCwd = true;
        launch.cwd = *options.cwd;
    }
    return launch;
}

/// Whether the options carry an abort signal that has already fired. A
/// throwing probe is treated as aborted (the signal accessors do not throw
/// in practice; this keeps the spawn-throws / exec-rejects contract total).
bool signalAborted(const SpawnOptions& options) {
    if (!options.aborted) return false;
    try {
        return options.aborted();
    } catch (...) {
        return true;
    }
}

/// Timeout/abort watchdog: one detached polling thread per spawn/exec, and
/// ONLY when a timeout or an abort probe is in play. Polls every ~5ms until
/// `closed()` reports the child finished; on deadline/abort it fires
/// `killTree(false)` once and escalates to `killTree(true)` (SIGKILL on
/// POSIX) after a short grace period, so a SIGTERM-ignoring child still
/// dies. Both callbacks lock their own state mutex and re-check `closed`
/// under it (a close between the poll and the kill stays a no-op). The
/// abort probe runs OUTSIDE any lock: `AbortSignal::aborted()` can fire
/// user listeners, which may re-enter the handle. Never throws (the probe
/// is caught, `closed`/`killTree` are our own locked state ops, and the
/// thread body catches everything - the reader-thread precedent).
void startWatchdog(const SpawnOptions& options,
                   std::function<bool()> closed,
                   std::function<void(bool)> killTree) {
    const bool hasTimeout = options.timeoutMs > 0.0;
    if (!hasTimeout && !options.aborted) return;
    const auto deadline =
        std::chrono::steady_clock::now() +
        std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double, std::milli>(options.timeoutMs));
    const std::function<bool()> aborted = options.aborted;
    try {
        std::thread([deadline, hasTimeout, aborted, closed = std::move(closed),
                     killTree = std::move(killTree)]() {
            try {
                bool fired = false;
                bool escalated = false;
                std::chrono::steady_clock::time_point firedAt{};
                for (;;) {
                    std::this_thread::sleep_for(
                        std::chrono::milliseconds(5));
                    if (closed()) return;
                    const auto now = std::chrono::steady_clock::now();
                    bool expired = hasTimeout && now >= deadline;
                    if (!expired && aborted) {
                        try {
                            expired = aborted();
                        } catch (...) {
                            expired = true;
                        }
                    }
                    if (expired && !fired) {
                        killTree(false);
                        fired = true;
                        firedAt = now;
                    } else if (fired && !escalated &&
                               now - firedAt >=
                                   std::chrono::milliseconds(250)) {
                        killTree(true);
                        escalated = true;
                    }
                }
            } catch (...) {
            }
        }).detach();
    } catch (...) {
        // Best-effort: a watchdog that cannot start leaves the child
        // running; failing a launched spawn over its timer would be worse.
    }
}

std::shared_ptr<SpawnState> startSpawn(const std::string& cmd,
                                       const std::vector<std::string>& args,
                                       const SpawnOptions& options) {
    // An already-aborted signal fails the launch BEFORE anything starts
    // (spawn throws synchronously - the pinned contract).
    if (signalAborted(options)) {
        throw Thrown::make("process.spawn: aborted");
    }
    auto state = std::make_shared<SpawnState>();
    std::string error;
    const detail::LaunchOptions launch = launchOptionsFor(options);
    if (!detail::launchChild(cmd, args, launch, state->child, error)) {
        throw Thrown::make("process.spawn: " + error);
    }
    EventLoop& loop = currentLoop();
    loop.retainExternal();
    try {
        // Two threads per spawn, not three (no waiter): stderr first, so
        // its handle is stored in `state->errThread` before the stdout
        // thread is created; the stdout reader then owns the join. The
        // stdout thread is created last and detached in-place, so the
        // failure path below never has a live stdout/waiter thread to
        // join: if its creation throws there is no such thread, if
        // stderr's creation throws no thread exists at all. (The former
        // third, waiter thread was created by moving both reader handles
        // into a detached lambda - one extra thread creation serialized
        // into every launch.)
        state->errThread = std::thread(pumpStderr, state, std::ref(loop));
        std::thread(pumpStdoutAndWait, state, std::ref(loop)).detach();
    } catch (const std::system_error& ex) {
        detail::killChild(state->child);
        if (state->errThread.joinable()) {
            try {
                state->errThread.join();
            } catch (...) {
            }
        }
        detail::closeChild(state->child);
        loop.releaseExternal();
        throw Thrown::make(std::string("process.spawn: ") + ex.what());
    }
    // Timeout/abort watchdog (see `startWatchdog`): no-ops unless the
    // options carry a timeout or a signal probe. The callbacks re-check
    // `closed` under the state mutex, so a watchdog firing after the exit
    // task was posted is a no-op.
    startWatchdog(
        options,
        [state]() {
            std::lock_guard<std::mutex> lock(state->mutex);
            return state->closed;
        },
        [state](bool force) {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (!state->closed) detail::killChildTree(state->child, force);
        });
    return state;
}

/// Read one pipe into `out`; runs on a reader thread of `exec`.
void collectChunks(detail::ChildProcess& child, std::string& out) {
    std::vector<char> buffer(kPumpBufferSize);
    std::size_t got = 0;
    while (detail::readChunk(child, true, buffer.data(), buffer.size(), got)) {
        out.append(buffer.data(), got);
    }
}

/// The exec child's shared state (the SpawnState shape minus listeners):
/// the watchdog locks `mutex` to kill, the reader thread locks it only to
/// close - the pipe reads and the wait run unlocked (nothing else writes
/// those fields until both readers are done and the child has exited).
struct ExecState {
    std::mutex mutex;
    detail::ChildProcess child;
    bool closed = false;
};

void runExec(Promise<ExecResult> result, EventLoop& loop,
             const std::shared_ptr<ExecState>& state) {
    ExecResult out;
    std::string err;
    std::thread errThread(
        [state, &err]() { collectChunks(state->child, err); });
    std::vector<char> buffer(kPumpBufferSize);
    std::size_t got = 0;
    while (detail::readChunk(state->child, false, buffer.data(),
                             buffer.size(), got)) {
        out.out.append(buffer.data(), got);
    }
    if (errThread.joinable()) errThread.join();
    out.err = std::move(err);
    detail::waitChild(state->child);
    out.exitCode = detail::childExitCode(state->child);
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        detail::closeChild(state->child);
        state->closed = true;
    }
    loop.postFromThread([result, out = std::move(out), &loop]() mutable {
        result.fulfill(std::move(out));
        loop.releaseExternal();
    });
}

}  // namespace

void initArgv(int argc, char** argvPtr) {
    std::vector<std::string>& store = argvStore();
    store.clear();
    for (int i = 0; i < argc; ++i) {
        store.push_back(argvPtr[i] != nullptr ? argvPtr[i] : std::string());
    }
}

Array<std::string> argv() {
    const std::vector<std::string>& store = argvStore();
    if (store.empty()) return makeArray(std::vector<std::string>{"cp3"});
    return makeArray(store);
}

namespace {

// Monotonic origin for `process.uptime()` and `hrtime()`. uv_hrtime() is
// nanoseconds from an arbitrary origin with an unchanged frequency, so a
// delta against this stamp is the process lifetime.
const uint64_t kProcessStartNs = uv_hrtime();

}  // namespace

std::string cwd() {
    std::vector<char> buffer(4096);
    size_t size = buffer.size();
    int rc = uv_cwd(buffer.data(), &size);
    if (rc == UV_ENOBUFS) {
        buffer.assign(size + 1, '\0');
        size = buffer.size();
        rc = uv_cwd(buffer.data(), &size);
    }
    if (rc != 0) {
        throw Thrown::make(std::string("process.cwd: ") + uv_strerror(rc));
    }
    return std::string(buffer.data(), size);
}

void chdir(const std::string& path) {
    const int rc = uv_chdir(path.c_str());
    if (rc != 0) {
        throw Thrown::make(std::string("process.chdir: ") + uv_strerror(rc));
    }
}

std::int32_t pid() { return static_cast<std::int32_t>(uv_os_getpid()); }
std::int32_t ppid() { return static_cast<std::int32_t>(uv_os_getppid()); }

double uptime() {
    const uint64_t now = uv_hrtime();
    const uint64_t delta = now >= kProcessStartNs ? now - kProcessStartNs : 0;
    return static_cast<double>(delta) / 1e9;
}

MemoryUsage memoryUsage() {
    MemoryUsage report;
    size_t rss = 0;
    if (uv_resident_set_memory(&rss) == 0) {
        report.rss = static_cast<double>(rss);
    }
    return report;
}

std::tuple<double, double> hrtime() {
    const uint64_t ns = uv_hrtime();
    return {static_cast<double>(ns / 1000000000ULL),
            static_cast<double>(ns % 1000000000ULL)};
}

SpawnHandle::~SpawnHandle() = default;

void SpawnHandle::addChunkListener(const std::string& event,
                                   std::function<void(const std::string&)> listener) const {
    if (!state_) return;
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (event == "stderr") {
        state_->error.push_back(std::move(listener));
    } else {
        state_->data.push_back(std::move(listener));
    }
}

void SpawnHandle::addExitListener(std::function<void(std::int32_t)> listener) const {
    if (!state_) return;
    std::lock_guard<std::mutex> lock(state_->mutex);
    state_->exits.push_back(std::move(listener));
}

void SpawnHandle::write(const std::string& input) const {
    if (!state_) return;
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->closed || state_->stdinClosed) return;
    detail::writeChild(state_->child, input);
}

void SpawnHandle::write(const ::cp3::runtime::buffer::Buffer& input) const {
    if (!state_) return;
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->closed || state_->stdinClosed) return;
    detail::writeChild(state_->child, std::string(input.view()));
}

void SpawnHandle::closeStdin() const {
    if (!state_) return;
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->stdinClosed || state_->closed) return;
    state_->stdinClosed = true;
    detail::closeChildStdin(state_->child);
}

Promise<std::int32_t> SpawnHandle::wait() const {
    if (!state_) return Promise<std::int32_t>::resolve(0);
    Promise<std::int32_t> promise = Promise<std::int32_t>::pending();
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->exited) {
        // Already exited (possibly before this handle was even asked):
        // resolve immediately with the recorded code.
        return Promise<std::int32_t>::resolve(state_->exitCode);
    }
    state_->waiters.push_back(promise);
    return promise;
}

void SpawnHandle::kill() const { kill(false); }

void SpawnHandle::kill(bool tree) const {
    if (!state_) return;
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->closed) return;
    if (tree) {
        detail::killChildTree(state_->child, false);
    } else {
        detail::killChild(state_->child);
    }
}

// -----------------------------------------------------------------------------
// spawn: the public entry points (it was accidentally dropped in 412e3c98)
// -----------------------------------------------------------------------------
SpawnHandle spawn(const std::string& cmd, const std::vector<std::string>& args) {
    return spawn(cmd, args, SpawnOptions());
}

SpawnHandle spawn(const std::string& cmd, const std::vector<std::string>& args,
                  const SpawnOptions& options) {
    return SpawnHandle(startSpawn(cmd, args, options));
}

// -----------------------------------------------------------------------------
// stdout / stderr streams
// -----------------------------------------------------------------------------
// Each surface gets its own stream object; the stream's constructor chooses
// the target C++ stream, so `stdout.write` and `stderr.write` reach the right
// place with no `this`-pointer tricks.
namespace {
    // One concrete stream per C++ stream; `toStderr_` selects the fd / console
    // handle for the TTY probes (fd 1 vs 2, STD_OUTPUT vs STD_ERROR).
    class Stream : public process::StdioStream {
    public:
        Stream(std::ostream* out, bool toStderr)
            : out_(out), toStderr_(toStderr) {}
        void write(const std::string& text) override {
            if (out_) {
                *out_ << text;
                out_->flush();
            }
        }
        void write(const ::cp3::runtime::buffer::Buffer& buffer) override {
            if (!out_) return;
            writeBytes(buffer.view());
            out_->flush();
        }
        void writev(
            const std::vector<::cp3::runtime::buffer::Buffer>& buffers) override {
            if (!out_) return;
            for (const auto& buffer : buffers) writeBytes(buffer.view());
            out_->flush();  // the single flush at the end (empty list: no-op)
        }
        void flush() override {
            if (out_) out_->flush();
        }
        bool isTTY() const override { return terminalIsTTY(); }
        double columns() const override {
            double cols = 0.0, rows = 0.0;
            terminalSize(cols, rows);
            return cols;
        }
        double rows() const override {
            double cols = 0.0, rows = 0.0;
            terminalSize(cols, rows);
            return rows;
        }

    private:
        void writeBytes(std::string_view bytes) {
            if (!bytes.empty()) {
                out_->write(bytes.data(),
                            static_cast<std::streamsize>(bytes.size()));
            }
        }
#if defined(_WIN32)
        HANDLE stdHandle() const {
            return GetStdHandle(toStderr_ ? STD_ERROR_HANDLE
                                          : STD_OUTPUT_HANDLE);
        }
        bool terminalIsTTY() const {
            const HANDLE handle = stdHandle();
            if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
                return false;
            }
            CONSOLE_SCREEN_BUFFER_INFO info{};
            return GetConsoleScreenBufferInfo(handle, &info) != 0;
        }
        void terminalSize(double& cols, double& rows) const {
            cols = 0.0;
            rows = 0.0;
            const HANDLE handle = stdHandle();
            if (handle == nullptr || handle == INVALID_HANDLE_VALUE) return;
            CONSOLE_SCREEN_BUFFER_INFO info{};
            if (GetConsoleScreenBufferInfo(handle, &info) != 0) {
                cols = static_cast<double>(info.dwSize.X);
                rows = static_cast<double>(info.dwSize.Y);
            }
        }
#else
        int fd() const { return toStderr_ ? 2 : 1; }
        bool terminalIsTTY() const { return ::isatty(fd()) != 0; }
        void terminalSize(double& cols, double& rows) const {
            cols = 0.0;
            rows = 0.0;
            struct winsize ws {};
            if (::isatty(fd()) != 0 &&
                ::ioctl(fd(), TIOCGWINSZ, &ws) == 0) {
                cols = static_cast<double>(ws.ws_col);
                rows = static_cast<double>(ws.ws_row);
            }
        }
#endif
        std::ostream* out_;
        bool toStderr_;
    };
    Stream& kStdout() { static Stream s(&std::cout, false); return s; }
    Stream& kStderr() { static Stream s(&std::cerr, true); return s; }
}  // namespace

process::StdioStream& processStdout() { return kStdout(); }
process::StdioStream& processStderr() { return kStderr(); }

}  // namespace cp3::runtime::process

namespace cp3::runtime::process {

Promise<ExecResult> exec(const std::string& cmd,
                         const std::vector<std::string>& args) {
    return exec(cmd, args, SpawnOptions());
}

Promise<ExecResult> exec(const std::string& cmd,
                         const std::vector<std::string>& args,
                         const SpawnOptions& options) {
    // An already-aborted signal rejects before anything launches (exec's
    // half of the pinned contract; spawn throws instead).
    if (signalAborted(options)) {
        return Promise<ExecResult>::reject(
            Thrown::make("process.exec: aborted"));
    }
    auto state = std::make_shared<ExecState>();
    std::string error;
    const detail::LaunchOptions launch = launchOptionsFor(options);
    if (!detail::launchChild(cmd, args, launch, state->child, error)) {
        return Promise<ExecResult>::reject(
            Thrown::make(std::string("process.exec: " + error)));
    }
    // `exec` never feeds stdin; close the parent's end so a child that reads
    // stdin sees EOF instead of waiting forever.
    detail::closeChildStdin(state->child);
    EventLoop& loop = currentLoop();
    Promise<ExecResult> result = Promise<ExecResult>::pending();
    loop.retainExternal();
    try {
        std::thread(runExec, result, std::ref(loop), state).detach();
    } catch (const std::system_error& ex) {
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            detail::killChild(state->child);
            detail::closeChild(state->child);
            state->closed = true;
        }
        loop.releaseExternal();
        return Promise<ExecResult>::reject(
            Thrown::make(std::string("process.exec: ") + ex.what()));
    }
    // Timeout/abort watchdog: on expiry it kills the tree and `runExec`
    // still RESOLVES with the captured output + termination exit code (the
    // preserved exec contract - only launch failures reject).
    startWatchdog(
        options,
        [state]() {
            std::lock_guard<std::mutex> lock(state->mutex);
            return state->closed;
        },
        [state](bool force) {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (!state->closed) detail::killChildTree(state->child, force);
        });
    return result;
}

}  // namespace cp3::runtime::process

// =============================================================================
// Lifecycle + stdin (ledger L, appended; see cp3/std/process.hpp).
// =============================================================================
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <deque>

namespace cp3::runtime::process {

namespace {

// ---------------------------------------------------------------------------
// Lifecycle registry. Registration happens on the caller (loop) thread; the
// signal path snapshots under the mutex and invokes on the loop thread, so no
// listener ever runs inside the OS signal handler itself.
// ---------------------------------------------------------------------------
struct LifecycleState {
    std::mutex mutex;
    std::vector<ExitListener> exit;
    std::vector<std::pair<std::string, SignalListener>> signals;
    std::vector<RejectionListener> rejections;
    std::atomic<bool> hooksRan{false};
    std::atomic<bool> exitArmed{false};
    std::atomic<bool> signalsInstalled{false};
    std::atomic<bool> handlingSignal{false};
};

LifecycleState& lifecycle() {
    // Leaked on purpose: static-destructor order must never matter - the
    // atexit handler can run after every other static is gone.
    static LifecycleState* state = new LifecycleState();
    return *state;
}

std::vector<ExitListener> snapshotExit() {
    std::lock_guard<std::mutex> lock(lifecycle().mutex);
    return lifecycle().exit;
}

void armExitHook() {
    LifecycleState& st = lifecycle();
    bool expected = false;
    if (st.exitArmed.compare_exchange_strong(expected, true)) {
        std::atexit([]() { runExitHooks(exitCode()); });
    }
}

void onOsSignal(int sig) {
    const char* name = sig == SIGINT ? "SIGINT" : "SIGTERM";
    const std::int32_t code = sig == SIGINT ? 130 : 143;
    // Async-signal-safety: only atomic stores + the loop's thread-safe post
    // (mutex + condition variable). No allocation, no listener invocation.
    LifecycleState& st = lifecycle();
    bool expected = false;
    if (!st.handlingSignal.compare_exchange_strong(expected, true)) return;
    // Capture state by reference: the registry is process-lifetime.
    try {
        currentLoop().postFromThread([name, code]() {
            handleSignal(name, code);
        });
    } catch (...) {
        st.handlingSignal.store(false);
    }
}

}  // namespace

void addExitListener(ExitListener listener) {
    armExitHook();
    std::lock_guard<std::mutex> lock(lifecycle().mutex);
    lifecycle().exit.push_back(std::move(listener));
}

void addShutdownHook(ExitListener listener) { addExitListener(std::move(listener)); }

void addSignalListener(const std::string& signal, SignalListener listener) {
    installSignalHandlers();
    armExitHook();
    std::lock_guard<std::mutex> lock(lifecycle().mutex);
    lifecycle().signals.emplace_back(signal, std::move(listener));
}

void addRejectionListener(RejectionListener listener) {
    std::lock_guard<std::mutex> lock(lifecycle().mutex);
    lifecycle().rejections.push_back(std::move(listener));
}

bool exitHooksRan() { return lifecycle().hooksRan.load(); }

void runExitHooks(std::int32_t code) {
    LifecycleState& st = lifecycle();
    bool expected = false;
    if (!st.hooksRan.compare_exchange_strong(expected, true)) return;
    for (auto& hook : snapshotExit()) {
        try {
            hook(code);
        } catch (...) {
            // A throwing hook must not stop the remaining hooks or the exit.
        }
    }
}

void installSignalHandlers() {
    LifecycleState& st = lifecycle();
    bool expected = false;
    if (!st.signalsInstalled.compare_exchange_strong(expected, true)) return;
    std::signal(SIGINT, onOsSignal);
    std::signal(SIGTERM, onOsSignal);
}

void handleSignal(const std::string& signal, std::int32_t code) {
    LifecycleState& st = lifecycle();
    std::vector<SignalListener> handlers;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        for (auto& entry : st.signals) {
            if (entry.first == signal) handlers.push_back(entry.second);
        }
    }
    for (auto& handler : handlers) {
        try {
            handler(signal);
        } catch (...) {
        }
    }
    // Graceful exit: exit hooks run, then the process ends with 128+signum.
    runExitHooks(code);
    st.handlingSignal.store(false);
    exit(code);
}

bool emitUnhandledRejection(const std::string& reason) {
    std::vector<RejectionListener> handlers;
    {
        std::lock_guard<std::mutex> lock(lifecycle().mutex);
        handlers = lifecycle().rejections;
    }
    if (handlers.empty()) return false;
    for (auto& handler : handlers) {
        try {
            handler(reason);
        } catch (...) {
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// stdin pump. One reader thread block-reads fd 0 (std::fread, portable on
// pipes and terminals) and posts drain tasks; all consumer state lives under
// the mutex and delivery happens on the loop thread.
// ---------------------------------------------------------------------------
namespace {

struct StdinState {
    std::mutex mutex;
    EventLoop* loop = nullptr;
    bool started = false;
    bool retained = false;
    bool eof = false;
    bool closed = false;
    std::string raw;                       // every byte read, for readAll
    std::deque<std::string> lines;         // complete lines not yet consumed
    std::string partial;                   // bytes after the last '\n'
    bool hasPartial = false;               // partial holds a final unterminated line
    std::deque<Promise<std::string>> pendingLines;
    std::deque<Promise<std::string>> pendingAll;
    std::deque<Promise<Array<std::string>>> pendingLinesAll;
    // Raw reads (`read`/`readInto`): a SEPARATE cursor (`rawCursor`) over the
    // same accumulated `raw` bytes, fed by the same reader thread. It never
    // touches the line queue/partial, and the line consumers never touch it,
    // so the two families cannot steal each other's bytes - mixing them in
    // one program is unsupported (documented in cp3/std/process.hpp).
    // `raw` itself is retained whole (readAll's contract), so the cursor is
    // just an offset, never an erase.
    struct PendingRawRead {
        bool into = false;
        Promise<::cp3::runtime::buffer::Buffer> readPromise;
        Promise<double> intoPromise;
        ::cp3::runtime::buffer::Buffer target;
    };
    std::size_t rawCursor = 0;
    std::deque<PendingRawRead> pendingRawReads;
    std::vector<std::function<void(std::string)>> lineListeners;
    std::vector<std::function<void(std::string)>> closeListeners;
};

StdinState& stdinState() {
    static StdinState* state = new StdinState();
    return *state;
}

/// Serves queued raw reads from the `rawCursor` position (loop thread only:
/// called at the end of `drainStdin` and directly by the read entry points,
/// whose callers are loop-thread generated code - promises settle on the
/// loop thread only). A `read()` takes every byte currently available (one
/// chunk); a `readInto` takes up to the target length and copies into the
/// target at offset 0 before settling. At EOF with nothing available the
/// settle is the empty Buffer / 0. Successive reads never lose bytes: the
/// cursor only advances past bytes handed out.
void drainRawReads() {
    StdinState& st = stdinState();
    struct Done {
        bool into = false;
        Promise<::cp3::runtime::buffer::Buffer> readPromise;
        Promise<double> intoPromise;
        std::string bytes;
        std::size_t count = 0;
    };
    std::vector<Done> done;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        while (!st.pendingRawReads.empty()) {
            const std::size_t available = st.raw.size() - st.rawCursor;
            if (available == 0 && !st.eof) break;
            StdinState::PendingRawRead pending =
                std::move(st.pendingRawReads.front());
            st.pendingRawReads.pop_front();
            Done entry;
            entry.into = pending.into;
            entry.readPromise = std::move(pending.readPromise);
            entry.intoPromise = std::move(pending.intoPromise);
            if (pending.into) {
                const std::size_t take =
                    std::min(available, pending.target.view().size());
                if (take > 0) {
                    std::memcpy(pending.target.nativeWritableData(),
                                st.raw.data() + st.rawCursor, take);
                    st.rawCursor += take;
                }
                entry.count = take;
            } else {
                entry.bytes.assign(st.raw.data() + st.rawCursor, available);
                st.rawCursor += available;
            }
            done.push_back(std::move(entry));
        }
    }
    for (auto& entry : done) {
        if (entry.into) {
            entry.intoPromise.fulfill(static_cast<double>(entry.count));
        } else {
            entry.readPromise.fulfill(::cp3::runtime::buffer::Buffer::copyNative(
                entry.bytes.data(), entry.bytes.size()));
        }
    }
}

void drainStdin() {
    StdinState& st = stdinState();
    std::vector<std::string> newLines;
    std::vector<Promise<std::string>> linePromises;
    std::vector<Promise<std::string>> allPromises;
    std::vector<Promise<Array<std::string>>> linesAllPromises;
    std::vector<std::function<void(std::string)>> lineListeners;
    std::vector<std::function<void(std::string)>> closeListeners;
    std::string allText;
    std::vector<std::string> allLines;
    bool eof = false;
    bool release = false;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        newLines.assign(st.lines.begin(), st.lines.end());
        st.lines.clear();
        eof = st.eof;
        lineListeners = st.lineListeners;
        while (!st.pendingLines.empty() && !newLines.empty()) {
            linePromises.push_back(std::move(st.pendingLines.front()));
            st.pendingLines.pop_front();
        }
        if (eof) {
            allText = st.raw;
            std::string cur;
            for (char ch : st.raw) {
                if (ch == '\n') {
                    if (!cur.empty() && cur.back() == '\r') cur.pop_back();
                    allLines.push_back(cur);
                    cur.clear();
                } else {
                    cur.push_back(ch);
                }
            }
            if (!cur.empty()) {
                if (!cur.empty() && cur.back() == '\r') cur.pop_back();
                allLines.push_back(cur);
            }
            while (!st.pendingAll.empty()) {
                allPromises.push_back(std::move(st.pendingAll.front()));
                st.pendingAll.pop_front();
            }
            while (!st.pendingLinesAll.empty()) {
                linesAllPromises.push_back(std::move(st.pendingLinesAll.front()));
                st.pendingLinesAll.pop_front();
            }
            while (!st.pendingLines.empty()) {
                linePromises.push_back(std::move(st.pendingLines.front()));
                st.pendingLines.pop_front();
            }
            closeListeners = st.closeListeners;
            if (st.retained) {
                st.retained = false;
                release = true;
            }
        }
    }
    // Pending readLine promises consume the drained lines in order.
    std::size_t consumed = 0;
    for (auto& promise : linePromises) {
        if (consumed < newLines.size()) {
            promise.fulfill(newLines[consumed++]);
        } else {
            promise.fulfill(std::string());
        }
    }
    // Unconsumed lines stay queued for later readLine calls.
    if (consumed < newLines.size()) {
        std::lock_guard<std::mutex> lock(st.mutex);
        for (std::size_t i = consumed; i < newLines.size(); ++i) {
            st.lines.push_back(newLines[i]);
        }
    }
    for (auto& promise : allPromises) promise.fulfill(allText);
    for (auto& promise : linesAllPromises) {
        promise.fulfill(makeArray<std::string>(allLines));
    }
    // Line listeners are an observation tap over every drained line.
    for (auto& line : newLines) {
        for (auto& listener : lineListeners) {
            try { listener(line); } catch (...) {}
        }
    }
    if (eof) {
        for (auto& listener : closeListeners) {
            try { listener(std::string()); } catch (...) {}
        }
        if (release && st.loop != nullptr) st.loop->releaseExternal();
    }
    // Raw reads settle after the line family in the same drain (separate
    // cursors - order between the families is unobservable by construction).
    drainRawReads();
}

void stdinReaderMain() {
    StdinState& st = stdinState();
    char buffer[4096];
    for (;;) {
        std::size_t got = std::fread(buffer, 1, sizeof(buffer), stdin);
        bool done = got == 0;
        {
            std::lock_guard<std::mutex> lock(st.mutex);
            if (got > 0) {
                st.raw.append(buffer, got);
                st.partial.append(buffer, got);
                std::string::size_type pos = 0;
                for (;;) {
                    std::string::size_type nl = st.partial.find('\n', pos);
                    if (nl == std::string::npos) break;
                    std::string line = st.partial.substr(pos, nl - pos);
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    st.lines.push_back(line);
                    pos = nl + 1;
                }
                st.partial.erase(0, pos);
                st.hasPartial = !st.partial.empty();
            }
            if (done) {
                st.eof = true;
                if (st.hasPartial) {
                    std::string tail = st.partial;
                    if (!tail.empty() && tail.back() == '\r') tail.pop_back();
                    st.lines.push_back(tail);
                    st.partial.clear();
                    st.hasPartial = false;
                }
            }
        }
        if (st.loop != nullptr) {
            st.loop->postFromThread([]() { drainStdin(); });
        }
        if (done) return;
    }
}

void startStdinReader() {
    StdinState& st = stdinState();
    std::lock_guard<std::mutex> lock(st.mutex);
    if (st.started) return;
    st.started = true;
    st.loop = &currentLoop();
    st.loop->retainExternal();
    st.retained = true;
    try {
        std::thread(stdinReaderMain).detach();
    } catch (...) {
        st.started = false;
        st.retained = false;
        st.loop->releaseExternal();
        st.eof = true;
        st.loop->postFromThread([]() { drainStdin(); });
    }
}

// ---------------------------------------------------------------------------
// Terminal raw mode (`stdin.setRawMode`): fd 0 only, saved on first enable,
// restored on disable (and at exit via atexit). A no-op when stdin is not a
// TTY - `isatty` on POSIX, the console-mode probe on Windows (a pipe has no
// console mode to get or set). The state is leaked on purpose (the lifecycle
// pattern above): the atexit restore can run after every static is gone.
// ---------------------------------------------------------------------------
struct RawModeState {
    bool active = false;
    bool atexitArmed = false;
#if defined(_WIN32)
    DWORD savedMode = 0;
#else
    termios saved{};
#endif
};

RawModeState& rawModeState() {
    static RawModeState* state = new RawModeState();
    return *state;
}

void stdinSetRawMode(bool enabled) {
    RawModeState& st = rawModeState();
#if defined(_WIN32)
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    if (input == nullptr || input == INVALID_HANDLE_VALUE) return;
    DWORD current = 0;
    if (GetConsoleMode(input, &current) == 0) return;  // not a console
    if (enabled) {
        if (st.active) return;
        const DWORD raw = current & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT);
        if (SetConsoleMode(input, raw) == 0) return;
        st.savedMode = current;
        st.active = true;
    } else {
        if (!st.active) return;
        SetConsoleMode(input, st.savedMode);
        st.active = false;
    }
#else
    if (::isatty(STDIN_FILENO) == 0) return;
    if (enabled) {
        if (st.active) return;
        termios original{};
        if (::tcgetattr(STDIN_FILENO, &original) != 0) return;
        termios raw = original;
        raw.c_lflag &= ~(ICANON | ECHO);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        if (::tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) return;
        st.saved = original;
        st.active = true;
    } else {
        if (!st.active) return;
        ::tcsetattr(STDIN_FILENO, TCSANOW, &st.saved);
        st.active = false;
    }
#endif
    if (st.active && !st.atexitArmed) {
        st.atexitArmed = true;
        std::atexit([]() { stdinSetRawMode(false); });
    }
}

}  // namespace

Promise<std::string> stdinReadAll() {
    startStdinReader();
    StdinState& st = stdinState();
    Promise<std::string> promise = Promise<std::string>::pending();
    bool done = false;
    std::string text;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        if (st.closed || st.eof) {
            done = true;
            text = st.raw;
        } else {
            st.pendingAll.push_back(promise);
        }
    }
    if (done) promise.fulfill(text);
    return promise;
}

Promise<Array<std::string>> stdinReadLines() {
    startStdinReader();
    StdinState& st = stdinState();
    Promise<Array<std::string>> promise = Promise<Array<std::string>>::pending();
    bool done = false;
    std::vector<std::string> lines;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        if (st.closed || st.eof) {
            done = true;
            std::string cur;
            for (char ch : st.raw) {
                if (ch == '\n') {
                    if (!cur.empty() && cur.back() == '\r') cur.pop_back();
                    lines.push_back(cur);
                    cur.clear();
                } else {
                    cur.push_back(ch);
                }
            }
            if (!cur.empty()) {
                if (!cur.empty() && cur.back() == '\r') cur.pop_back();
                lines.push_back(cur);
            }
        } else {
            st.pendingLinesAll.push_back(promise);
        }
    }
    if (done) promise.fulfill(makeArray<std::string>(lines));
    return promise;
}

Promise<std::string> stdinReadLine() {
    startStdinReader();
    StdinState& st = stdinState();
    Promise<std::string> promise = Promise<std::string>::pending();
    bool done = false;
    std::string line;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        if (!st.lines.empty()) {
            done = true;
            line = st.lines.front();
            st.lines.pop_front();
        } else if (st.closed || st.eof) {
            done = true;
        } else {
            st.pendingLines.push_back(promise);
        }
    }
    if (done) promise.fulfill(line);
    return promise;
}

Promise<::cp3::runtime::buffer::Buffer> stdinRead() {
    startStdinReader();
    StdinState& st = stdinState();
    StdinState::PendingRawRead pending;
    pending.into = false;
    pending.readPromise =
        Promise<::cp3::runtime::buffer::Buffer>::pending();
    auto promise = pending.readPromise;
    bool closed = false;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        // Closed stdin stops accepting new reads: settle EOF-style at once
        // instead of queueing (already-pending reads are untouched).
        if (st.closed) {
            closed = true;
        } else {
            st.pendingRawReads.push_back(std::move(pending));
        }
    }
    if (closed) {
        return Promise<::cp3::runtime::buffer::Buffer>::resolve(
            ::cp3::runtime::buffer::Buffer());
    }
    // Serve immediately when bytes are already buffered (the caller is the
    // loop thread, so settling here is the same shape as `stdinReadLine`
    // fulfilling an already-queued line before returning).
    drainRawReads();
    return promise;
}

Promise<double> stdinReadInto(const ::cp3::runtime::buffer::Buffer& buffer) {
    // Zero-length buffer: 0 immediately, without even starting the reader
    // (the pinned contract).
    if (buffer.view().empty()) return Promise<double>::resolve(0.0);
    startStdinReader();
    StdinState& st = stdinState();
    StdinState::PendingRawRead pending;
    pending.into = true;
    pending.intoPromise = Promise<double>::pending();
    pending.target = buffer;
    auto promise = pending.intoPromise;
    bool closed = false;
    {
        std::lock_guard<std::mutex> lock(st.mutex);
        // Closed stdin stops accepting new reads: settle EOF-style at once
        // instead of queueing (already-pending reads are untouched).
        if (st.closed) {
            closed = true;
        } else {
            st.pendingRawReads.push_back(std::move(pending));
        }
    }
    if (closed) return Promise<double>::resolve(0.0);
    drainRawReads();
    return promise;
}

void stdinAddLineListener(std::function<void(std::string)> listener) {
    startStdinReader();
    std::lock_guard<std::mutex> lock(stdinState().mutex);
    if (stdinState().closed) return;
    stdinState().lineListeners.push_back(std::move(listener));
}

void stdinAddCloseListener(std::function<void(std::string)> listener) {
    startStdinReader();
    std::lock_guard<std::mutex> lock(stdinState().mutex);
    if (stdinState().closed) return;
    stdinState().closeListeners.push_back(std::move(listener));
}

void stdinClose() {
    std::lock_guard<std::mutex> lock(stdinState().mutex);
    stdinState().closed = true;
}

void StdinStream::addLineListener(std::function<void(std::string)> listener) {
    stdinAddLineListener(std::move(listener));
}

void StdinStream::addCloseListener(std::function<void(std::string)> listener) {
    stdinAddCloseListener(std::move(listener));
}

void StdinStream::setRawMode(bool enabled) { stdinSetRawMode(enabled); }

StdinStream& processStdin() {
    static StdinStream stream;
    return stream;
}

}  // namespace cp3::runtime::process
