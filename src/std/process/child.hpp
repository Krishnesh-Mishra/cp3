// =============================================================================
// src/std/process/child.hpp - PRIVATE platform child-process primitives.
//
// The small OS surface behind `process.exec`/`process.spawn`
// (src/std/process/runtime.cpp): launch a child with piped stdio, block on
// reads/waits, write stdin, kill and clean up. One implementation per
// platform in child.cpp; the caller owns the threading (worker threads that
// post onto the event loop, src/std/process/runtime.cpp).
//
// This header is NOT part of the generated-code ABI tree
// (src/std/process/include); runtime.cpp includes it by relative path and the
// native row compiles child.cpp as a runtime TU.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace cp3::runtime::process::detail {

/// The platform handles of one launched child.
struct ChildProcess {
#if defined(_WIN32)
    void* process = nullptr;  // HANDLE: the child process
    void* readOut = nullptr;  // HANDLE: our read end of the child's stdout
    void* readErr = nullptr;  // HANDLE: our read end of the child's stderr
    void* writeIn = nullptr;  // HANDLE: our write end of the child's stdin
#else
    int pid = -1;
    int readOut = -1;
    int readErr = -1;
    int writeIn = -1;
    int exitStatus = 0;
#endif
};

/// Launch-time knobs resolved by the runtime layer (`spawn`/`exec` options):
/// the child working directory and the child's COMPLETE environment block
/// (already merged: `process.env` contents plus the `options.env` overlay,
/// empty values deleted). `hasEnv == false` keeps the platform default
/// (inherit the OS environment); the runtime always passes a merged block.
struct LaunchOptions {
    bool hasCwd = false;
    std::string cwd;
    bool hasEnv = false;
    std::vector<std::pair<std::string, std::string>> env;
};

/// Launch `cmd` with `args` and piped stdin/stdout/stderr. On failure returns
/// false and sets `error` to the platform's message; `child` then holds no
/// open handles. An invalid `cwd` is a launch failure on both platforms
/// (Windows: `CreateProcessA` fails; POSIX: an error pipe reports the child's
/// `chdir`/`exec` errno before `launchChild` returns).
bool launchChild(const std::string& cmd, const std::vector<std::string>& args,
                 const LaunchOptions& options, ChildProcess& child,
                 std::string& error);

/// Blocking read of one chunk (`false` on EOF or error; `got` may then be 0).
bool readChunk(ChildProcess& child, bool fromStderr, char* buffer,
               std::size_t capacity, std::size_t& got);

/// Block until the child exits.
void waitChild(ChildProcess& child);

/// The child's exit code (call after waitChild, before closeChild). The exact
/// std integer width is `i32` (cp3/host/std_integer.hpp).
std::int32_t childExitCode(ChildProcess& child);

/// Write to the child's stdin (best effort: partial writes are not retried).
void writeChild(ChildProcess& child, const std::string& data);

/// Terminate the child (`TerminateProcess` / `SIGTERM`).
void killChild(ChildProcess& child);

/// Terminate the child's whole descendant tree. Windows: a Toolhelp32
/// snapshot BFS over parent links finds every descendant of the root pid,
/// then each is terminated (descendants first, root last through its open
/// handle). POSIX: the child is launched as its own process-group leader
/// (`setpgid` in child and parent), so one `killpg` reaches the tree;
/// `force` escalates `SIGTERM` to `SIGKILL` (Windows is always forceful).
void killChildTree(ChildProcess& child, bool force);

/// Close the parent's stdin end early, so a child that reads stdin sees EOF
/// (`process.exec` never feeds stdin; `process.spawn` keeps it open for
/// `write`).
void closeChildStdin(ChildProcess& child);

/// Release every handle this struct owns. Idempotent.
void closeChild(ChildProcess& child);

}  // namespace cp3::runtime::process::detail
