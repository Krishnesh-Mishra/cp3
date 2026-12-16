// =============================================================================
// src/std/process/child.cpp - platform child-process primitives (see child.hpp).
//
// Windows: CreateProcessA with anonymous pipes; the argument vector is joined
// with the Windows C-runtime quoting rules, so a generated `process.exec("git",
// ["status", "--porcelain"])` reaches the child exactly as passed. POSIX:
// fork + execvp (or execve with a manual PATH search when a merged env block
// is supplied) with pipe()d stdio, the child in its own process group, and a
// CLOEXEC error pipe so cwd/exec failures report as launch failures. The
// POSIX branch is written but not exercised on the Windows dev machine
// (recorded in the wave report).
// =============================================================================
#include "child.hpp"

#include <cstdio>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#else
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace cp3::runtime::process::detail {

#if defined(_WIN32)

namespace {

/// Quote one argument for the Windows C runtime's command-line parser: the
/// documented backslash/quote doubling rules.
std::string quoteWinArg(const std::string& arg) {
    if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) {
        return arg;
    }
    std::string out = "\"";
    for (auto it = arg.begin();;) {
        unsigned backslashes = 0;
        while (it != arg.end() && *it == '\\') {
            ++it;
            ++backslashes;
        }
        if (it == arg.end()) {
            out.append(backslashes * 2, '\\');
            break;
        }
        if (*it == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
        } else {
            out.append(backslashes, '\\');
            out.push_back(*it);
        }
    }
    out.push_back('"');
    return out;
}

std::string buildWinCommandLine(const std::string& cmd,
                                const std::vector<std::string>& args) {
    std::string line = quoteWinArg(cmd);
    for (const std::string& arg : args) {
        line.push_back(' ');
        line += quoteWinArg(arg);
    }
    return line;
}

std::string winErrorMessage(const std::string& cmd) {
    return "cannot start '" + cmd + "' (Windows error " +
           std::to_string(static_cast<unsigned long>(GetLastError())) + ")";
}

bool makePipe(HANDLE& readEnd, HANDLE& writeEnd) {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;  // the CHILD end must be inheritable
    return CreatePipe(&readEnd, &writeEnd, &sa, 0) != 0;
}

/// The double-NUL `K=V` environment block `CreateProcessA` takes. Built from
/// the already-merged entries (empty values never reach this layer: the
/// runtime's merge treats "" as "absent", so every entry here is real).
std::string buildWinEnvBlock(
    const std::vector<std::pair<std::string, std::string>>& env) {
    std::string block;
    for (const auto& [key, value] : env) {
        block += key;
        block.push_back('=');
        block += value;
        block.push_back('\0');
    }
    block.push_back('\0');  // final terminator (an empty env is just "\0")
    return block;
}

}  // namespace

bool launchChild(const std::string& cmd, const std::vector<std::string>& args,
                 const LaunchOptions& options, ChildProcess& child,
                 std::string& error) {
    HANDLE outRead = nullptr, outWrite = nullptr, errRead = nullptr,
           errWrite = nullptr, inRead = nullptr, inWrite = nullptr;
    if (!makePipe(outRead, outWrite) || !makePipe(errRead, errWrite) ||
        !makePipe(inRead, inWrite)) {
        error = "cannot create the child's pipes (Windows error " +
                std::to_string(static_cast<unsigned long>(GetLastError())) + ")";
        return false;
    }
    // The parent's ends must NOT leak into the child, or EOF never arrives.
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = outWrite;
    si.hStdError = errWrite;
    si.hStdInput = inRead;
    PROCESS_INFORMATION pi{};
    std::string line = buildWinCommandLine(cmd, args);
    // A caller-supplied environment block REPLACES the child's environment
    // (`lpEnvironment`); the runtime always supplies the merged
    // `process.env` + overlay block. `lpCurrentDirectory` failing (invalid
    // cwd) fails the launch here, which is exactly the pinned semantics.
    std::string envBlock = options.hasEnv ? buildWinEnvBlock(options.env)
                                          : std::string();
    const BOOL ok = CreateProcessA(
        nullptr, line.data(), nullptr, nullptr, TRUE, 0,
        options.hasEnv ? envBlock.data() : nullptr,
        options.hasCwd ? options.cwd.c_str() : nullptr, &si, &pi);
    // The child owns its ends from here on (inherited through bInheritHandles).
    CloseHandle(outWrite);
    CloseHandle(errWrite);
    CloseHandle(inRead);
    if (!ok) {
        error = winErrorMessage(cmd);
        CloseHandle(outRead);
        CloseHandle(errRead);
        CloseHandle(inWrite);
        return false;
    }
    CloseHandle(pi.hThread);
    child.process = pi.hProcess;
    child.readOut = outRead;
    child.readErr = errRead;
    child.writeIn = inWrite;
    return true;
}

bool readChunk(ChildProcess& child, bool fromStderr, char* buffer,
               std::size_t capacity, std::size_t& got) {
    const HANDLE handle =
        static_cast<HANDLE>(fromStderr ? child.readErr : child.readOut);
    DWORD read = 0;
    const BOOL ok = ReadFile(handle, buffer, static_cast<DWORD>(capacity), &read,
                             nullptr);
    got = read;
    return ok && read > 0;
}

void waitChild(ChildProcess& child) {
    WaitForSingleObject(static_cast<HANDLE>(child.process), INFINITE);
}

std::int32_t childExitCode(ChildProcess& child) {
    DWORD code = 0;
    GetExitCodeProcess(static_cast<HANDLE>(child.process), &code);
    return static_cast<std::int32_t>(code);
}

void writeChild(ChildProcess& child, const std::string& data) {
    if (child.writeIn == nullptr) return;
    DWORD written = 0;
    WriteFile(static_cast<HANDLE>(child.writeIn), data.data(),
              static_cast<DWORD>(data.size()), &written, nullptr);
}

void killChild(ChildProcess& child) {
    if (child.process != nullptr) {
        TerminateProcess(static_cast<HANDLE>(child.process), 1);
    }
}

void killChildTree(ChildProcess& child, bool /*force*/) {
    if (child.process == nullptr) return;
    const HANDLE rootHandle = static_cast<HANDLE>(child.process);
    const DWORD rootPid = GetProcessId(rootHandle);
    if (rootPid == 0) {
        killChild(child);
        return;
    }
    // One snapshot of the (pid, ppid) table, then a BFS from the root pid:
    // every descendant is collected BEFORE anything is terminated, so a
    // dying intermediate parent cannot orphan a not-yet-visited subtree
    // (reparenting only happens at exit, which the snapshot precedes).
    std::vector<std::pair<DWORD, DWORD>> edges;  // (pid, parent pid)
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        if (Process32First(snapshot, &entry) != 0) {
            do {
                edges.emplace_back(entry.th32ProcessID,
                                   entry.th32ParentProcessID);
            } while (Process32Next(snapshot, &entry) != 0);
        }
        CloseHandle(snapshot);
    }
    std::vector<DWORD> tree;
    tree.push_back(rootPid);
    for (std::size_t i = 0; i < tree.size(); ++i) {
        for (const auto& [pid, ppid] : edges) {
            if (ppid != tree[i]) continue;
            bool seen = false;
            for (DWORD known : tree) {
                if (known == pid) {
                    seen = true;
                    break;
                }
            }
            if (!seen) tree.push_back(pid);
        }
    }
    // Descendants first (deepest discovered last in BFS order), the root
    // last through the handle we already own - no reopen race for it.
    for (std::size_t i = tree.size(); i-- > 1;) {
        HANDLE target = OpenProcess(PROCESS_TERMINATE, FALSE, tree[i]);
        if (target != nullptr) {
            TerminateProcess(target, 1);
            CloseHandle(target);
        }
    }
    TerminateProcess(rootHandle, 1);
}

void closeChildStdin(ChildProcess& child) {
    if (child.writeIn != nullptr) {
        CloseHandle(static_cast<HANDLE>(child.writeIn));
        child.writeIn = nullptr;
    }
}

void closeChild(ChildProcess& child) {
    auto close = [](void*& handle) {
        if (handle != nullptr) {
            CloseHandle(static_cast<HANDLE>(handle));
            handle = nullptr;
        }
    };
    close(child.writeIn);
    close(child.readOut);
    close(child.readErr);
    close(child.process);
}

#else  // POSIX

bool launchChild(const std::string& cmd, const std::vector<std::string>& args,
                 const LaunchOptions& options, ChildProcess& child,
                 std::string& error) {
    int outPipe[2] = {-1, -1}, errPipe[2] = {-1, -1}, inPipe[2] = {-1, -1};
    int execErrPipe[2] = {-1, -1};
    if (pipe(outPipe) != 0 || pipe(errPipe) != 0 || pipe(inPipe) != 0 ||
        pipe(execErrPipe) != 0) {
        error = "cannot create the child's pipes (" + std::string(strerror(errno)) + ")";
        return false;
    }
    // The launch-error pipe is CLOEXEC: a successful exec closes the write
    // end (the parent reads EOF = launched), while a `chdir`/`exec` failure
    // writes its errno first (the parent reaps the child and reports a
    // launch failure - an invalid `cwd` must not masquerade as exit 127).
    fcntl(execErrPipe[1], F_SETFD, FD_CLOEXEC);
    const pid_t pid = fork();
    if (pid < 0) {
        error = "cannot fork (" + std::string(strerror(errno)) + ")";
        close(outPipe[0]); close(outPipe[1]);
        close(errPipe[0]); close(errPipe[1]);
        close(inPipe[0]); close(inPipe[1]);
        close(execErrPipe[0]); close(execErrPipe[1]);
        return false;
    }
    if (pid == 0) {
        // Child: own process group first (so the parent's `killpg` reaches
        // the whole tree; the parent repeats `setpgid` race-proof), then
        // wire the pipes onto stdio, chdir, and exec.
        setpgid(0, 0);
        auto failLaunch = [&execErrPipe](int errNo) {
            const int value = errNo;
            ssize_t ignored = ::write(execErrPipe[1], &value, sizeof(value));
            (void)ignored;
            _exit(127);
        };
        dup2(inPipe[0], 0);
        dup2(outPipe[1], 1);
        dup2(errPipe[1], 2);
        close(inPipe[0]); close(inPipe[1]);
        close(outPipe[0]); close(outPipe[1]);
        close(errPipe[0]); close(errPipe[1]);
        close(execErrPipe[0]);
        if (options.hasCwd && chdir(options.cwd.c_str()) != 0) {
            failLaunch(errno);
        }
        std::vector<char*> argv;
        argv.reserve(args.size() + 2);
        argv.push_back(const_cast<char*>(cmd.c_str()));
        for (const std::string& arg : args) {
            argv.push_back(const_cast<char*>(arg.c_str()));
        }
        argv.push_back(nullptr);
        if (!options.hasEnv) {
            execvp(cmd.c_str(), argv.data());
            failLaunch(errno);
        }
        // A merged environment block goes through `execve`, which does NOT
        // search PATH - so the search happens here, over the child's PATH
        // (its merged env first, then ours, then the conventional default).
        std::vector<std::string> envStrings;
        envStrings.reserve(options.env.size());
        for (const auto& [key, value] : options.env) {
            envStrings.push_back(key + "=" + value);
        }
        std::vector<char*> envp;
        envp.reserve(envStrings.size() + 1);
        for (std::string& entry : envStrings) {
            envp.push_back(entry.data());
        }
        envp.push_back(nullptr);
        std::vector<std::string> candidates;
        if (cmd.find('/') != std::string::npos) {
            candidates.push_back(cmd);
        } else {
            std::string path;
            for (const auto& [key, value] : options.env) {
                if (key == "PATH") {
                    path = value;
                    break;
                }
            }
            if (path.empty()) {
                if (const char* ours = getenv("PATH")) path = ours;
            }
            if (path.empty()) path = "/usr/bin:/bin";
            std::size_t start = 0;
            for (;;) {
                const std::size_t colon = path.find(':', start);
                const std::string dir =
                    path.substr(start, colon == std::string::npos
                                           ? std::string::npos
                                           : colon - start);
                candidates.push_back(dir.empty() ? cmd : dir + "/" + cmd);
                if (colon == std::string::npos) break;
                start = colon + 1;
            }
        }
        int lastError = ENOENT;
        for (const std::string& candidate : candidates) {
            execve(candidate.c_str(), argv.data(), envp.data());
            lastError = errno;
        }
        failLaunch(lastError);
    }
    close(inPipe[0]);
    close(outPipe[1]);
    close(errPipe[1]);
    close(execErrPipe[1]);
    // Race-proof the process group: if the child has not led its group yet
    // this installs it from here; if it already exec'd, this fails harmlessly
    // and the child's own `setpgid` has already happened.
    (void)setpgid(pid, pid);
    int launchErrno = 0;
    std::size_t gotBytes = 0;
    char* dst = reinterpret_cast<char*>(&launchErrno);
    for (;;) {
        const ssize_t read = ::read(execErrPipe[0], dst + gotBytes,
                                    sizeof(launchErrno) - gotBytes);
        if (read < 0 && errno == EINTR) continue;
        if (read <= 0) break;
        gotBytes += static_cast<std::size_t>(read);
        if (gotBytes >= sizeof(launchErrno)) break;
    }
    close(execErrPipe[0]);
    if (gotBytes == sizeof(launchErrno)) {
        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
        close(outPipe[0]);
        close(errPipe[0]);
        close(inPipe[1]);
        error = "cannot start '" + cmd + "' (" + std::string(strerror(launchErrno)) + ")";
        return false;
    }
    child.pid = static_cast<int>(pid);
    child.readOut = outPipe[0];
    child.readErr = errPipe[0];
    child.writeIn = inPipe[1];
    return true;
}

bool readChunk(ChildProcess& child, bool fromStderr, char* buffer,
               std::size_t capacity, std::size_t& got) {
    const int fd = fromStderr ? child.readErr : child.readOut;
    const ssize_t read = ::read(fd, buffer, capacity);
    got = read > 0 ? static_cast<std::size_t>(read) : 0;
    return read > 0;
}

void waitChild(ChildProcess& child) {
    int status = 0;
    while (waitpid(child.pid, &status, 0) < 0 && errno == EINTR) {
    }
    child.exitStatus = status;
}

std::int32_t childExitCode(ChildProcess& child) {
    if (WIFEXITED(child.exitStatus)) {
        return static_cast<std::int32_t>(WEXITSTATUS(child.exitStatus));
    }
    if (WIFSIGNALED(child.exitStatus)) {
        return static_cast<std::int32_t>(128 + WTERMSIG(child.exitStatus));
    }
    return -1;
}

void writeChild(ChildProcess& child, const std::string& data) {
    if (child.writeIn < 0) return;
    std::size_t offset = 0;
    while (offset < data.size()) {
        const ssize_t written =
            ::write(child.writeIn, data.data() + offset, data.size() - offset);
        if (written <= 0) return;
        offset += static_cast<std::size_t>(written);
    }
}

void killChild(ChildProcess& child) {
    if (child.pid > 0) {
        ::kill(child.pid, SIGTERM);
    }
}

void killChildTree(ChildProcess& child, bool force) {
    if (child.pid <= 0) return;
    const int sig = force ? SIGKILL : SIGTERM;
    // The child leads its own process group (see launchChild), so the group
    // signal reaches every descendant that did not itself call `setpgid`.
    // A failed `killpg` (group not installed - both `setpgid` calls somehow
    // missed) falls back to signalling the root pid directly.
    if (::killpg(child.pid, sig) != 0) {
        ::kill(child.pid, sig);
    }
}

void closeChildStdin(ChildProcess& child) {
    if (child.writeIn >= 0) {
        close(child.writeIn);
        child.writeIn = -1;
    }
}

void closeChild(ChildProcess& child) {
    for (int* fd : {&child.writeIn, &child.readOut, &child.readErr}) {
        if (*fd >= 0) {
            close(*fd);
            *fd = -1;
        }
    }
    child.pid = -1;
}

#endif  // _WIN32

}  // namespace cp3::runtime::process::detail
