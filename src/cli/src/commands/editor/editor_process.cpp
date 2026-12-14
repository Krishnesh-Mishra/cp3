// =============================================================================
// src/cli/src/commands/editor_process.cpp - editor CLI argv + quiet execution.
//
// OWNERSHIP: cli module (src/cli/**). Implements the process half of
// detail/editor.hpp. Windows `.cmd`/`.bat` entry points are launched through
// `cmd.exe /c` so CreateProcess/_spawnvp can run them.
// =============================================================================
#include "detail/editor/editor.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#  include <fcntl.h>
#  include <io.h>
#  include <windows.h>
#else
#  include <fcntl.h>
#  include <unistd.h>
#endif

namespace cp3::cli {

namespace {

#if defined(_WIN32)
bool endsWithNoCase(const std::string& text, const char* suffix) {
    const std::size_t length = std::strlen(suffix);
    if (text.size() < length) return false;
    for (std::size_t i = 0; i < length; ++i) {
        char a = text[text.size() - length + i];
        char b = suffix[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}
#endif  // _WIN32

bool needsCommandShell(const std::string& cli) {
#if defined(_WIN32)
    return endsWithNoCase(cli, ".cmd") || endsWithNoCase(cli, ".bat");
#else
    (void)cli;
    return false;
#endif
}

#if defined(_WIN32)
// cmd.exe parses the text after /c itself. Passing that text through
// runProcess would escape its inner quotes a second time for the C runtime.
int runEditorBatch(const std::vector<std::string>& args) {
    char systemDir[MAX_PATH];
    const auto len = GetSystemDirectoryA(systemDir, MAX_PATH);
    if (!len || len >= MAX_PATH) return -1;
    const std::string shell = std::string(systemDir) + "\\cmd.exe";
    std::string line = "cmd.exe /d /v:off /s /c \"";
    for (std::size_t i = 2; i < args.size(); ++i) {
        // Quotes, line breaks and environment expansion cannot safely be
        // passed as literal path components through a batch script.
        if (args[i].find_first_of("\"%\r\n") != std::string::npos) return -1;
        if (i > 2) line += ' ';
        line += '"' + args[i] + '"';
    }
    line += '"';
    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessA(shell.c_str(), line.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) return -1;
    CloseHandle(process.hThread);
    DWORD code = 0;
    const bool ok = WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    return ok ? static_cast<int>(code) : -1;
}
#endif

}  // namespace

std::vector<std::string> editorCommand(const std::string& cli,
                                       const std::vector<std::string>& args) {
    std::vector<std::string> command;
    command.reserve(args.size() + 3);
    if (needsCommandShell(cli)) {
        command.push_back("cmd.exe");
        command.push_back("/c");
    }
    command.push_back(cli);
    command.insert(command.end(), args.begin(), args.end());
    return command;
}

int runEditorCommand(const std::vector<std::string>& command) {
    return runProcessQuiet(command);
}

int runProcessQuiet(const std::vector<std::string>& args) {
    std::fflush(stdout);
    std::fflush(stderr);
#if defined(_WIN32)
    const int outFd = _fileno(stdout);
    const int errFd = _fileno(stderr);
    const int savedOut = outFd >= 0 ? _dup(outFd) : -1;
    const int savedErr = errFd >= 0 ? _dup(errFd) : -1;
    const int nullFd = _open("NUL", _O_WRONLY);
    if (nullFd >= 0) {
        if (outFd >= 0) _dup2(nullFd, outFd);
        if (errFd >= 0) _dup2(nullFd, errFd);
        _close(nullFd);
    }
    const int result =
        args.size() >= 3 && endsWithNoCase(args[0], "cmd.exe") && args[1] == "/c"
            ? runEditorBatch(args)
            : runProcess(args);
    if (savedOut >= 0) {
        _dup2(savedOut, outFd);
        _close(savedOut);
    }
    if (savedErr >= 0) {
        _dup2(savedErr, errFd);
        _close(savedErr);
    }
    std::fflush(stdout);
    std::fflush(stderr);
    return result;
#else
    const int savedOut = dup(STDOUT_FILENO);
    const int savedErr = dup(STDERR_FILENO);
    const int nullFd = open("/dev/null", O_WRONLY);
    if (nullFd >= 0) {
        dup2(nullFd, STDOUT_FILENO);
        dup2(nullFd, STDERR_FILENO);
        close(nullFd);
    }
    const int result = runProcess(args);
    if (savedOut >= 0) {
        dup2(savedOut, STDOUT_FILENO);
        close(savedOut);
    }
    if (savedErr >= 0) {
        dup2(savedErr, STDERR_FILENO);
        close(savedErr);
    }
    std::fflush(stdout);
    std::fflush(stderr);
    return result;
#endif
}

}  // namespace cp3::cli
