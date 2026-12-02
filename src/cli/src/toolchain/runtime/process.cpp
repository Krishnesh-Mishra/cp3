// =============================================================================
// src/cli/src/toolchain/process.cpp - process execution DEFINITIONS for cp3c.
//
// OWNERSHIP: cli module (src/cli/**). Implements the process helpers declared in
// detail/util.hpp. Kept separate from util.cpp so the file-size budget covers
// independent concerns instead of one oversized platform file.
// =============================================================================
#include "detail/core/util.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <io.h>
#  include <process.h>
#  include <windows.h>
#else
#  include <cerrno>
#  include <csignal>
#  include <fcntl.h>
#  include <sys/types.h>
#  include <sys/wait.h>
#  include <unistd.h>
#endif

namespace cp3::cli {

#if defined(_WIN32)
namespace {
std::string windowsCommandLine(const std::vector<std::string>& args);
}
#endif

int runProcess(const std::vector<std::string>& args) {
    if (args.empty()) return -1;

#if defined(_WIN32)
    const std::string& exe = args.front();
    const bool fullPath = exe.find('/') != std::string::npos ||
                          exe.find('\\') != std::string::npos;
    // The bundle can live under Program Files. Quote both argv[0] and flags
    // such as --sysroot=<path> so they survive Windows command-line parsing.
    std::string commandLine = windowsCommandLine(args);
    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessA(fullPath ? exe.c_str() : nullptr, commandLine.data(),
                        nullptr, nullptr, TRUE, 0, nullptr, nullptr,
                        &startup, &process)) return -1;
    CloseHandle(process.hThread);
    DWORD code = 0;
    const bool gotCode = WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                         GetExitCodeProcess(process.hProcess, &code) != 0;
    CloseHandle(process.hProcess);
    return gotCode ? static_cast<int>(code) : -1;
#else
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        execvp(argv[0], argv.data());
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -1;
#endif
}

#if defined(_WIN32)
namespace {

// Quote one argv value according to the Windows command-line rules used by
// CommandLineToArgvW / the Microsoft C runtime. CreateProcess receives one
// command string even though the caller supplied a structured argv vector.
std::string quoteWindowsArgument(const std::string& value) {
    if (!value.empty() && value.find_first_of(" \t\n\v\"") == std::string::npos) {
        return value;
    }
    std::string out(1, '"');
    std::size_t slashes = 0;
    for (const char ch : value) {
        if (ch == '\\') {
            ++slashes;
            continue;
        }
        if (ch == '"') {
            out.append(slashes * 2 + 1, '\\');
            out.push_back('"');
            slashes = 0;
            continue;
        }
        out.append(slashes, '\\');
        slashes = 0;
        out.push_back(ch);
    }
    out.append(slashes * 2, '\\');
    out.push_back('"');
    return out;
}

std::string windowsCommandLine(const std::vector<std::string>& args) {
    std::string commandLine;
    for (const std::string& arg : args) {
        if (!commandLine.empty()) commandLine.push_back(' ');
        commandLine += quoteWindowsArgument(arg);
    }
    return commandLine;
}

void closeChildHandle(ChildProcess& child) noexcept {
    if (child.native == -1) return;
    CloseHandle(reinterpret_cast<HANDLE>(child.native));
    child.native = -1;
}

}  // namespace
#endif

bool startChildProcess(const std::vector<std::string>& args,
                       ChildProcess& child) {
    if (args.empty() || child.native != -1) return false;
#if defined(_WIN32)
    std::string commandLine = windowsCommandLine(args);
    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    // A separate process group lets `dev` request a clean shutdown without
    // sending Ctrl+C to the watcher itself. Stdout/stderr remain inherited.
    if (!CreateProcessA(args.front().c_str(), commandLine.data(), nullptr,
                        nullptr, TRUE, CREATE_NEW_PROCESS_GROUP, nullptr,
                        nullptr, &startup, &process)) {
        return false;
    }
    CloseHandle(process.hThread);
    child.native = reinterpret_cast<std::intptr_t>(process.hProcess);
    return true;
#else
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const std::string& arg : args) {
            argv.push_back(const_cast<char*>(arg.c_str()));
        }
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    child.native = static_cast<std::intptr_t>(pid);
    return true;
#endif
}

ChildProcessState pollChildProcess(ChildProcess& child, int& exitCode) {
    if (child.native == -1) return ChildProcessState::Failed;
#if defined(_WIN32)
    const HANDLE handle = reinterpret_cast<HANDLE>(child.native);
    const DWORD state = WaitForSingleObject(handle, 0);
    if (state == WAIT_TIMEOUT) return ChildProcessState::Running;
    if (state != WAIT_OBJECT_0) {
        closeChildHandle(child);
        return ChildProcessState::Failed;
    }
    DWORD code = 1;
    const bool gotCode = GetExitCodeProcess(handle, &code) != 0;
    closeChildHandle(child);
    if (!gotCode) return ChildProcessState::Failed;
    exitCode = static_cast<int>(code);
    return ChildProcessState::Exited;
#else
    const pid_t pid = static_cast<pid_t>(child.native);
    int status = 0;
    const pid_t result = waitpid(pid, &status, WNOHANG);
    if (result == 0) return ChildProcessState::Running;
    child.native = -1;
    if (result < 0) return ChildProcessState::Failed;
    if (WIFEXITED(status)) {
        exitCode = WEXITSTATUS(status);
        return ChildProcessState::Exited;
    }
    if (WIFSIGNALED(status)) {
        exitCode = 128 + WTERMSIG(status);
        return ChildProcessState::Exited;
    }
    return ChildProcessState::Failed;
#endif
}

void stopChildProcess(ChildProcess& child) noexcept {
    if (child.native == -1) return;
#if defined(_WIN32)
    const HANDLE handle = reinterpret_cast<HANDLE>(child.native);
    DWORD processId = GetProcessId(handle);
    if (processId != 0) (void)GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, processId);
    if (WaitForSingleObject(handle, 1500) == WAIT_TIMEOUT) {
        (void)TerminateProcess(handle, 1);
        (void)WaitForSingleObject(handle, INFINITE);
    }
    closeChildHandle(child);
#else
    const pid_t pid = static_cast<pid_t>(child.native);
    (void)kill(pid, SIGTERM);
    int status = 0;
    for (int attempt = 0; attempt < 15; ++attempt) {
        const pid_t result = waitpid(pid, &status, WNOHANG);
        if (result == pid || (result < 0 && errno == ECHILD)) {
            child.native = -1;
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    (void)kill(pid, SIGKILL);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    child.native = -1;
#endif
}

int runProcessCapture(const std::vector<std::string>& args, std::string& out) {
    if (args.empty()) return -1;
    static std::atomic_uint counter{0};
    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();
    const unsigned sequence = counter.fetch_add(1, std::memory_order_relaxed);
#if defined(_WIN32)
    const long pid = _getpid();
#else
    const long pid = static_cast<long>(getpid());
#endif
    std::error_code ec;
    const fs::path log =
        fs::temp_directory_path(ec) /
        ("cp3-capture-" + std::to_string(pid) + "_" + std::to_string(stamp) +
         "_" + std::to_string(sequence) + ".log");
    if (ec) return -1;
    int rc = -1;
#if defined(_WIN32)
    SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    const HANDLE output = CreateFileW(log.c_str(), GENERIC_WRITE,
                                      FILE_SHARE_READ | FILE_SHARE_DELETE,
                                      &inheritable, CREATE_NEW,
                                      FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (output == INVALID_HANDLE_VALUE) return -1;
    HANDLE input = nullptr;
    const HANDLE self = GetCurrentProcess();
    if (!DuplicateHandle(self, GetStdHandle(STD_INPUT_HANDLE), self, &input,
                         0, TRUE, DUPLICATE_SAME_ACCESS)) {
        input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            &inheritable, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (input != INVALID_HANDLE_VALUE) {
        STARTUPINFOA startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = input;
        startup.hStdOutput = output;
        startup.hStdError = output;
        PROCESS_INFORMATION process{};
        std::string commandLine = windowsCommandLine(args);
        // Redirect only this child. Swapping the parent's CRT descriptors can
        // leave its inheritable stdout pointing at a temporary probe log.
        if (CreateProcessA(nullptr, commandLine.data(), nullptr, nullptr, TRUE,
                           0, nullptr, nullptr, &startup, &process)) {
            CloseHandle(process.hThread);
            DWORD code = 0;
            if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                GetExitCodeProcess(process.hProcess, &code)) {
                rc = static_cast<int>(code);
            }
            CloseHandle(process.hProcess);
        }
        CloseHandle(input);
    }
    CloseHandle(output);
#else
    const int output = open(log.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (output < 0) return -1;
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    const pid_t childPid = fork();
    if (childPid == 0) {
        if (dup2(output, STDOUT_FILENO) < 0 || dup2(output, STDERR_FILENO) < 0) _exit(127);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    close(output);
    if (childPid > 0) {
        int status = 0;
        pid_t result;
        do { result = waitpid(childPid, &status, 0); } while (result < 0 && errno == EINTR);
        if (result == childPid && WIFEXITED(status)) rc = WEXITSTATUS(status);
    }
#endif
    readTextFile(log, out);
    fs::remove(log, ec);
    return rc;
}

std::string describeCommand(const std::vector<std::string>& args) {
    std::string out;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (i != 0) out.push_back(' ');
        const bool needsQuote = args[i].find(' ') != std::string::npos;
        if (needsQuote) out.push_back('"');
        out += args[i];
        if (needsQuote) out.push_back('"');
    }
    return out;
}

}  // namespace cp3::cli
