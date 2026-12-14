// =============================================================================
// cp3/std/process.hpp - `process` (std/process) backing: exit, argv, env,
// exec and spawn.
//
// OWNERSHIP: the std/process family (src/std/process/**). Additive to the
// generated-code ABI (D14).
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   process.exit(code)        -> `::cp3::runtime::process::exit(code)`
//   process.argv              -> `::cp3::runtime::process::argv()`
//   process.argv.length       -> `argv()->size()` (emitted directly by codegen)
//   process.env               -> `::cp3::runtime::process::envMap()`
//                                (the program-wide `Map<string, string>`;
//                                `.get`/`.set`/... lower through the
//                                std/collections member tables)
//   process.exec(cmd, args)   -> `::cp3::runtime::process::exec(cmd, args)`
//                                (Promise<ExecResult>; members map
//                                stdout->out, stderr->err, exitCode->exitCode)
//   process.spawn(cmd, args)  -> `::cp3::runtime::process::spawn(cmd, args)`
//                                (SpawnHandle; `.on("data"|"stderr"|"exit")`,
//                                `.write(..)`, `.kill()`)
//   process.cwd()             -> `::cp3::runtime::process::cwd()`
//   process.chdir(path)       -> `::cp3::runtime::process::chdir(path)`
//   process.pid / .ppid       -> `pid()` / `ppid()` (scalar readers)
//   process.uptime()          -> `uptime()` (process lifetime in seconds)
//   process.memoryUsage()     -> `MemoryUsage` (rss only; rest 0)
//   process.stdout / .stderr  -> `cp3::runtime::process::StdioStream`
//                               (`.write(string)` -> C++ write; no newline)
//   process.hrtime()          -> `std::tuple<double, double>` ([sec, nsec])
//
// -----------------------------------------------------------------------------
// SEMANTICS
// -----------------------------------------------------------------------------
//   * exit(code): flushes stdout, then terminates the process with `code`
//     (Node `process.exit`, corpus-pinned by process_exit_zero/nonzero and
//     cli/run_exit_code_propagates). The code's exact width is the std
//     integer table's `i32`.
//   * argv(): the program-argument vector initArgv stored in main (argv[0] is
//     the program name, so argv().size() >= 1, as in Node). A program that
//     never imported std/process has no argv store; argv() then reports a
//     single "cp3" entry.
//   * envMap is the program-wide `process.env` `Map<string, string>`: created
//     on first use and seeded from the OS environment (an OS variable that is
//     present but EMPTY is absent, so `get(missing) === undefined` holds for
//     it as well). `env.load` writes into it through envSet. The OS
//     environment itself is never modified, so children of exec/spawn inherit
//     the OS environment only.
//   * exec: buffered. Resolves once, after the child exits, with stdout /
//     stderr / exitCode. It does NOT reject on a non-zero exit code; a
//     rejection is reserved for a command that cannot be started at all
//     (STDLIB docs §04, process section).
//   * spawn: returns immediately with a live handle; the child's stdout /
//     stderr chunks and its exit are delivered as loop tasks (a listener
//     registered after the child already produced output may miss it, the
//     usual EventEmitter caveat). A child that cannot be started throws
//     `Thrown` from spawn synchronously.
//   * Neither exec nor spawn re-enters the event loop: they use worker
//     threads that post onto the calling thread's loop (D71: one loop per
//     thread; no second loop).
//
// The environment map lives here (process owns `process.env`); the std/env
// family (src/std/env/include/cp3/std/env.hpp) composes it: `env.get` is
// `envGet` plus conversion/default/throw, `env.has` is `envHas`, and
// `env.load` parses a .env file into `envSet`.
// =============================================================================
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

// <cstdio> defines `stdout` / `stderr` as macros (the C stream FILE* handles).
// cp3's `process.stdout` / `process.stderr` are typed stream accessors, so the
// accessors are named `processStdout()` / `processStderr()` to avoid the macro
// clash entirely (codegen maps the cp3 member name onto them).

#include "cp3/async/eventloop.hpp"
#include "cp3/async/promise.hpp"
#include "cp3/core/error.hpp"
#include "cp3/core/value.hpp"
#include "cp3/std/collections.hpp"

#if !defined(_WIN32)
// The POSIX environment block (the seeding source of process.env); declared at
// global scope so the C symbol name is not namespace-mangled.
extern char** environ;
#endif

namespace cp3::runtime::process {

// -----------------------------------------------------------------------------
// process info: platform / arch / version / exitCode (STDLIB docs §04)
// -----------------------------------------------------------------------------
inline std::string platform() {
#if defined(_WIN32)
    return "win32";
#elif defined(__APPLE__)
    return "darwin";
#else
    return "linux";
#endif
}

inline std::string arch() {
#if defined(_M_X64) || defined(__x86_64__)
    return "x64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    return "arm64";
#else
    return "unknown";
#endif
}

inline std::string version() { return "v0.2.0"; }

// `process.exitCode`: a plain stored exit code (default 0). Assigning it does
// not exit; `process.exit(code)` terminates with `code` regardless. The exact
// width is the std integer table's `i32`; a TypeScript project sees `number`
// and codegen casts at the read site.
inline std::int32_t& exitCode() {
    static std::int32_t code_ = 0;
    return code_;
}

// -----------------------------------------------------------------------------
// exit (core, unchanged since the D72 split)
// -----------------------------------------------------------------------------
inline void exit(std::int32_t code) {
    // std::exit runs static destructors (which flush std::cout), but be
    // explicit: a generated program may have written through the C streams.
    std::cout.flush();
    std::fflush(nullptr);
    std::exit(static_cast<int>(code));
}

// -----------------------------------------------------------------------------
// argv
// -----------------------------------------------------------------------------
// `main` hands the C argument vector over before any cp3 statement runs
// (codegen emits the call as the first line of the generated `main`).
void initArgv(int argc, char** argv);

// The program arguments as a cp3 `string[]` (`Array<string>`); a fresh handle
// over the stored vector, so `.length` lowers to `argv()->size()`.
Array<std::string> argv();

// -----------------------------------------------------------------------------
// process information and high-resolution timing (docs §04)
// -----------------------------------------------------------------------------
/// `rss` is the real resident set size in bytes. The other fields keep the
/// Node result shape but are always 0 because cp3 has no managed heap.
struct MemoryUsage {
    double rss = 0.0;
    double heapTotal = 0.0;
    double heapUsed = 0.0;
    double external = 0.0;
    double arrayBuffers = 0.0;
};

std::string cwd();
void chdir(const std::string& path);
std::int32_t pid();
std::int32_t ppid();
double uptime();
MemoryUsage memoryUsage();
// `process.hrtime()` — Node's [seconds, nanoseconds] form; `uv_hrtime()`
// carries an arbitrary origin, so the pair is monotonic deltas, not absolute
// time.
std::tuple<double, double> hrtime();

// -----------------------------------------------------------------------------
// stdio: writable C++ streams surfaced as `process.stdout` / `process.stderr`
// (docs §04). These are typed as `StdioStream` so `.write` resolves even though
// the surface is just a plain C++ write with no newline.
// -----------------------------------------------------------------------------
class StdioStream {
public:
    /// Write `text` directly to the underlying C++ stream (stdout/stderr) with
    /// no newline appended, then flush. The stream is reference-counted so the
    /// handle remains usable while the program is alive.
    virtual void write(const std::string& text) = 0;
    virtual ~StdioStream() = default;
};

StdioStream& processStdout();
StdioStream& processStderr();

// -----------------------------------------------------------------------------
// process.env: the program-wide `Map<string, string>` (docs §04)
// -----------------------------------------------------------------------------
// One `KEY=VALUE` entry of the platform's environment block; a missing `=`,
// an empty key or an empty value is skipped (a present-but-EMPTY OS variable
// counts as unset, the process_env_get_unset semantics).
inline void seedEnvEntry(const collections::Map<std::string, std::string>& map,
                         const char* entry) {
    if (entry == nullptr) return;
    const char* equals = std::strchr(entry, '=');
    if (equals == nullptr || equals == entry || equals[1] == '\0') return;
    map->set(std::string(entry, equals), std::string(equals + 1));
}

// Created on first use and seeded from the OS environment; `env.load` and
// `process.env.set` write here. The OS environment itself is never modified:
// children of exec/spawn inherit the OS environment only.
inline collections::Map<std::string, std::string> envMap() {
    static collections::Map<std::string, std::string> store = [] {
        collections::Map<std::string, std::string> map =
            collections::makeMap<std::string, std::string>();
#if defined(_WIN32)
        for (char** entry = _environ; entry != nullptr && *entry != nullptr;
             ++entry) {
            seedEnvEntry(map, *entry);
        }
#else
        for (char** entry = environ; entry != nullptr && *entry != nullptr;
             ++entry) {
            seedEnvEntry(map, *entry);
        }
#endif
        return map;
    }();
    return store;
}

inline std::optional<std::string> envGet(const std::string& name) {
    return envMap()->get(name);
}

inline bool envHas(const std::string& name) { return envMap()->has(name); }

inline void envSet(const std::string& name, const std::string& value) {
    envMap()->set(name, value);
}

// -----------------------------------------------------------------------------
// exec: the buffered result (docs §04); `out`/`err` keep the C++ field names
// away from the `stdout`/`stderr` macros of <cstdio>, codegen maps back
// (stdout->out, stderr->err).
// -----------------------------------------------------------------------------
struct ExecResult {
    std::string out;
    std::string err;
    std::int32_t exitCode = 0;
};

// -----------------------------------------------------------------------------
// spawn: the live handle (docs §04). Pimpl: the state (child handles, listeners)
// is defined in src/std/process/runtime.cpp.
// -----------------------------------------------------------------------------
struct SpawnState;

class SpawnHandle {
public:
    SpawnHandle() = default;
    ~SpawnHandle();
    SpawnHandle(const SpawnHandle&) = default;
    SpawnHandle& operator=(const SpawnHandle&) = default;

    /// `p.on("data" | "stderr", (chunk: string) => void)` /
    /// `p.on("exit", (code: number) => void)`. A listener may also take no
    /// parameters at all (the nullary wrappers below). The event dispatch is
    /// a runtime string, so BOTH adapters instantiate for every listener; the
    /// one that does not fit the listener's shape compiles to an inert
    /// wrapper that is never attached, so a listener of the wrong shape for
    /// its event simply never fires (sema types the documented callbacks).
    template <class F>
    void on(const std::string& event, F&& listener) {
        if (event == "exit") {
            addExitListener(adaptExit(std::forward<F>(listener)));
        } else {
            addChunkListener(event, adaptChunk(std::forward<F>(listener)));
        }
    }

    /// Write to the child's stdin; a no-op once the child is gone.
    void write(const std::string& input);
    /// Terminate the child (the exit event still fires, with a non-zero code
    /// on Windows; a killed child reports the platform's termination code).
    void kill();

private:
    friend SpawnHandle spawn(const std::string& cmd,
                             const std::vector<std::string>& args);
    explicit SpawnHandle(std::shared_ptr<SpawnState> state)
        : state_(std::move(state)) {}

    void addChunkListener(const std::string& event,
                          std::function<void(const std::string&)> listener);
    void addExitListener(std::function<void(std::int32_t)> listener);

    template <class F>
    static std::function<void(const std::string&)> adaptChunk(F&& listener) {
        if constexpr (std::is_invocable_v<F&, const std::string&>) {
            // Covers by-value `std::string` listeners (the cp3 codegen
            // shape: the chunk is copied exactly once, here at this
            // boundary) and `const std::string&`/generic listeners (no
            // copy). A nullary listener is not invocable with an
            // argument, so it falls through to the wrapper below.
            return std::function<void(const std::string&)>(std::forward<F>(listener));
        } else if constexpr (std::is_invocable_v<F&>) {
            return [fn = std::forward<F>(listener)](const std::string&) mutable {
                fn();
            };
        } else if constexpr (std::is_invocable_v<F&, std::string&>) {
            // A mutable-reference listener cannot bind the delivered
            // const chunk; hand it a per-call copy (as the former
            // by-value signature effectively did), preserving mutation
            // isolation between listeners.
            return [fn = std::forward<F>(listener)](
                       const std::string& chunk) mutable {
                std::string copy(chunk);
                fn(copy);
            };
        } else {
            // The dead branch of `on`'s runtime dispatch (an exit-shaped
            // listener): never attached, only required to compile.
            return [](const std::string&) {};
        }
    }

    template <class F>
    static std::function<void(std::int32_t)> adaptExit(F&& listener) {
        if constexpr (std::is_invocable_v<F&, std::int32_t>) {
            return std::function<void(std::int32_t)>(std::forward<F>(listener));
        } else if constexpr (std::is_invocable_v<F&>) {
            return [fn = std::forward<F>(listener)](std::int32_t) mutable {
                fn();
            };
        } else {
            // The dead branch of `on`'s runtime dispatch (a chunk-shaped
            // listener): never attached, only required to compile.
            return [](std::int32_t) {};
        }
    }

    std::shared_ptr<SpawnState> state_;
};

// -----------------------------------------------------------------------------
// exec / spawn
// -----------------------------------------------------------------------------

/// Buffered: a Promise the caller awaits. A launch failure rejects with the
/// platform's message; a command that runs and fails resolves normally (check
/// `result.exitCode`). Never blocks the loop: reading happens on worker
/// threads that post the result back to the calling thread's loop.
Promise<ExecResult> exec(const std::string& cmd,
                         const std::vector<std::string>& args);

/// Streaming: the child starts before this returns; events are delivered as
/// loop tasks (the caller needs the event loop to drain, which codegen emits
/// for any program that spawns). Throws `Thrown` when the child cannot start.
SpawnHandle spawn(const std::string& cmd, const std::vector<std::string>& args);

// -----------------------------------------------------------------------------
// process lifecycle: `process.on` / `process.onShutdown` (ledger L, appended).
//
//   process.on("SIGINT" | "SIGTERM", (signal: string) => void)
//   process.on("exit", (code: number) => void)
//   process.on("unhandledRejection", (reason: string) => void)
//   process.onShutdown((code: number) => void)   // = on("exit")
//
// Semantics (server-agnostic graceful exit: no server/network coupling, the
// hook is plain process lifetime):
//   * "exit" / onShutdown listeners run exactly once, in registration order,
//     from an atexit handler, so they also fire on the plain `process.exit`
//     path (which ends in std::exit) without any change to that function.
//     They receive the stored exit code (0 unless `process.exitCode` /
//     `process.exit` set it; the signal path reports 128+signum).
//   * "SIGINT" / "SIGTERM" listeners run on the event-loop thread once the
//     OS signal arrives; afterwards the exit hooks run and the process ends
//     with 128+signum (130 / 143). Listeners are synchronous: async cleanup
//     must be started before the signal, not inside the handler.
//   * "unhandledRejection" listeners observe the rejection reason text. The
//     notification entry point is `emitUnhandledRejection` (returns whether
//     any listener ran); automatic D43 drain integration needs the lead's
//     one-line hook in promise.cpp (see the report) - until then a program
//     may call it from its own rejection surface.
//   * A listener may take the payload parameter or none (the SpawnHandle
//     adapters below, same convention). Unknown event names are ignored.
// -----------------------------------------------------------------------------

using ExitListener = std::function<void(std::int32_t)>;
using SignalListener = std::function<void(std::string)>;
using RejectionListener = std::function<void(std::string)>;

void addExitListener(ExitListener listener);
void addSignalListener(const std::string& signal, SignalListener listener);
void addRejectionListener(RejectionListener listener);
void addShutdownHook(ExitListener listener);

/// Runs every registered exit/shutdown hook once, in registration order;
/// later calls are no-ops. `code` is the payload each hook receives.
void runExitHooks(std::int32_t code);
/// True once the exit hooks have run (retired records are kept for atexit
/// idempotence; this only reports the once-only flag).
bool exitHooksRan();
/// Installs the SIGINT/SIGTERM handlers (idempotent; called on first use).
void installSignalHandlers();
/// Delivers one signal to its listeners, then runs the exit hooks and ends
/// the process with `code` (128+signum). Called by the OS signal handler via
/// the loop; not a cp3 surface.
void handleSignal(const std::string& signal, std::int32_t code);
/// Notifies "unhandledRejection" listeners with `reason`; returns true when
/// at least one listener ran.
bool emitUnhandledRejection(const std::string& reason);

namespace detail {

template <class F>
std::function<void(std::int32_t)> adaptExitListener(F&& listener) {
    if constexpr (std::is_invocable_v<F&, std::int32_t>) {
        return std::function<void(std::int32_t)>(std::forward<F>(listener));
    } else if constexpr (std::is_invocable_v<F&>) {
        return [fn = std::forward<F>(listener)](std::int32_t) mutable { fn(); };
    } else {
        return [](std::int32_t) {};
    }
}

template <class F>
std::function<void(std::string)> adaptStringListener(F&& listener) {
    if constexpr (std::is_invocable_v<F&, std::string&>) {
        return std::function<void(std::string)>(std::forward<F>(listener));
    } else if constexpr (std::is_invocable_v<F&>) {
        return [fn = std::forward<F>(listener)](std::string) mutable { fn(); };
    } else {
        return [](std::string) {};
    }
}

}  // namespace detail

/// `process.on(event, listener)`: "exit" takes the exit-code listener, the
/// signal/rejection events take the string listener. Both adapters are
/// instantiated (the SpawnHandle `on` convention); the one that does not fit
/// the listener's shape compiles to an inert wrapper.
template <class F>
void on(const std::string& event, F&& listener) {
    if (event == "exit") {
        addExitListener(detail::adaptExitListener(std::forward<F>(listener)));
    } else if (event == "SIGINT" || event == "SIGTERM") {
        addSignalListener(event,
                          detail::adaptStringListener(std::forward<F>(listener)));
    } else if (event == "unhandledRejection") {
        addRejectionListener(
            detail::adaptStringListener(std::forward<F>(listener)));
    }
}

/// `process.onShutdown(listener)`: the server-agnostic graceful-exit hook -
/// sugar for `on("exit", listener)`, spelled for shutdown-site callers.
template <class F>
void onShutdown(F&& listener) {
    addShutdownHook(detail::adaptExitListener(std::forward<F>(listener)));
}

// -----------------------------------------------------------------------------
// process.stdin: read-all / read-lines (ledger L, appended).
//
//   process.stdin.readAll()  -> Promise<string>       (all bytes to EOF)
//   process.stdin.readLines()-> Promise<string[]>     (all lines to EOF)
//   process.stdin.readLine() -> Promise<string>       (next line; "" on EOF)
//   process.stdin.on("line", (line: string) => void)
//   process.stdin.on("close", () => void)
//   process.stdin.close()    -> void (stops accepting new reads)
//
// One sibling reader thread pumps fd 0 and posts to the loop (the exec/spawn
// pattern); consumers share one buffered line queue, so successive readLine
// calls never lose bytes. `std/readline` delegates to this same pump;
// mixing with `console.input()` (which owns its own pump) is a race.
// -----------------------------------------------------------------------------

Promise<std::string> stdinReadAll();
Promise<Array<std::string>> stdinReadLines();
Promise<std::string> stdinReadLine();
void stdinAddLineListener(std::function<void(std::string)> listener);
void stdinAddCloseListener(std::function<void(std::string)> listener);
void stdinClose();

class StdinStream {
public:
    Promise<std::string> readAll() { return stdinReadAll(); }
    Promise<Array<std::string>> readLines() { return stdinReadLines(); }
    Promise<std::string> readLine() { return stdinReadLine(); }

    /// `stdin.on("line", cb)` / `stdin.on("close", cb)`; a listener may take
    /// no parameter. Unknown events are ignored.
    template <class F>
    void on(const std::string& event, F&& listener) {
        if (event == "close") {
            addCloseListener(detail::adaptStringListener(std::forward<F>(listener)));
        } else {
            addLineListener(detail::adaptStringListener(std::forward<F>(listener)));
        }
    }

    void close() { stdinClose(); }

private:
    void addLineListener(std::function<void(std::string)> listener);
    void addCloseListener(std::function<void(std::string)> listener);
};

StdinStream& processStdin();

}  // namespace cp3::runtime::process
