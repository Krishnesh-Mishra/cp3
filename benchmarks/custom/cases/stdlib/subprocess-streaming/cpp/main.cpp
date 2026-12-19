// subprocess-streaming (cpp entry) -- 96 concurrent-batch child processes.
//
// Build:  g++ -std=c++20 -O3 -o subprocess-streaming.exe main.cpp
// Run:    subprocess-streaming.exe
//
// Same workload, tokens, batching, fold definitions and output line in every
// language entry (see ../README.md).
//
// Mechanism: the C++ standard library has no process surface, so this entry
// uses the Windows platform API directly (CreateProcessA with anonymous
// pipes, one std::thread reader per stream folding ReadFile chunks as they
// arrive). Windows suite machine: token children are spelled through cmd /c;
// the sleeper is the ping executable spawned directly, for the orphan reason
// documented in ../README.md.

#ifndef _WIN32
#error "subprocess-streaming (cpp entry) is Windows-only: cmd /c and ping spellings"
#endif

#include <chrono>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>

#include <windows.h>

namespace {

constexpr int kBatches = 6;
constexpr int kBatch = 16;

struct StreamResult {
    long long bytes = 0;
    long long fold = 0;
};

struct ChildInfo {
    HANDLE process = nullptr;
    HANDLE outRead = nullptr;
    HANDLE errRead = nullptr;
    std::thread outThread;
    std::thread errThread;
    StreamResult out;
    StreamResult err;
};

void readPipe(HANDLE readEnd, StreamResult* result) {
    char buffer[4096];
    DWORD got = 0;
    while (ReadFile(readEnd, buffer, sizeof(buffer), &got, nullptr) && got > 0) {
        result->bytes += got;
        for (DWORD i = 0; i < got; ++i) {
            const unsigned char b = static_cast<unsigned char>(buffer[i]);
            if (b != 13 && b != 10) {  // CR/LF terminator is not a token byte
                result->fold += b;
            }
        }
    }
}

HANDLE openNull(DWORD access) {
    return CreateFileA("NUL", access, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void closeQuiet(HANDLE& handle) {
    if (handle != nullptr) {
        CloseHandle(handle);
        handle = nullptr;
    }
}

// Launch one child with piped stdout/stderr and NUL stdin. The command lines
// built here contain no spaces inside a token, so no quoting is needed.
bool launch(const std::string& commandLine, ChildInfo& child) {
    HANDLE outRead = nullptr, outWrite = nullptr;
    HANDLE errRead = nullptr, errWrite = nullptr;
    HANDLE nulIn = openNull(GENERIC_READ);
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    const bool pipesOk =
        nulIn != INVALID_HANDLE_VALUE &&
        CreatePipe(&outRead, &outWrite, &sa, 0) != 0 &&
        CreatePipe(&errRead, &errWrite, &sa, 0) != 0;
    if (!pipesOk) {
        closeQuiet(outRead);
        closeQuiet(outWrite);
        closeQuiet(errRead);
        closeQuiet(errWrite);
        closeQuiet(nulIn);
        return false;
    }
    // The parent's ends must not leak into the child, or EOF never arrives.
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = outWrite;
    si.hStdError = errWrite;
    si.hStdInput = nulIn;
    PROCESS_INFORMATION pi{};
    std::string line = commandLine;
    const BOOL ok = CreateProcessA(nullptr, line.data(), nullptr, nullptr, TRUE,
                                   0, nullptr, nullptr, &si, &pi);
    CloseHandle(outWrite);
    CloseHandle(errWrite);
    CloseHandle(nulIn);
    if (!ok) {
        closeQuiet(outRead);
        closeQuiet(errRead);
        return false;
    }
    CloseHandle(pi.hThread);
    child.process = pi.hProcess;
    child.outRead = outRead;
    child.errRead = errRead;
    return true;
}

void joinReaders(ChildInfo& child) {
    if (child.outThread.joinable()) child.outThread.join();
    if (child.errThread.joinable()) child.errThread.join();
    closeQuiet(child.outRead);
    closeQuiet(child.errRead);
}

void killAndReap(ChildInfo* children, int count) {
    for (int i = 0; i < count; ++i) {
        if (children[i].process != nullptr) {
            TerminateProcess(children[i].process, 1);
        }
    }
    for (int i = 0; i < count; ++i) {
        if (children[i].process != nullptr) {
            WaitForSingleObject(children[i].process, INFINITE);
        }
        joinReaders(children[i]);
        closeQuiet(children[i].process);
    }
}

DWORD exitCodeOf(HANDLE process) {
    DWORD code = 0;
    GetExitCodeProcess(process, &code);
    return code;
}

}  // namespace

int main() {
    long long stdoutBytes = 0;
    long long stderrBytes = 0;
    long long byteFold = 0;
    long long exit3Count = 0;

    for (int batch = 0; batch < kBatches; ++batch) {
        ChildInfo children[kBatch];
        int launched = 0;
        for (int i = 0; i < kBatch; ++i) {
            const int g = batch * kBatch + i;
            const std::string script =
                g % 2 == 0 ? "echo tok" + std::to_string(g)
                           : "echo tok" + std::to_string(g) + ">&2&exit 3";
            ChildInfo& child = children[launched];
            if (!launch("cmd /c " + script, child)) {
                std::cerr << "subprocess-streaming: cannot launch token " << g
                          << " (Windows error " << GetLastError() << ")\n";
                killAndReap(children, launched);
                return 1;
            }
            ++launched;
            child.outThread = std::thread(readPipe, child.outRead, &child.out);
            child.errThread = std::thread(readPipe, child.errRead, &child.err);
        }

        for (int i = 0; i < launched; ++i) {
            ChildInfo& child = children[i];
            WaitForSingleObject(child.process, INFINITE);
            const DWORD code = exitCodeOf(child.process);
            joinReaders(child);
            closeQuiet(child.process);
            stdoutBytes += child.out.bytes;
            stderrBytes += child.err.bytes;
            byteFold += child.out.fold + child.err.fold;
            if (code == 3) {
                ++exit3Count;
            }
        }
    }

    // Sleeper: ping with every standard stream on NUL (output discarded).
    HANDLE nulOut = openNull(GENERIC_WRITE);
    HANDLE nulErr = openNull(GENERIC_WRITE);
    HANDLE nulIn = openNull(GENERIC_READ);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = nulOut;
    si.hStdError = nulErr;
    si.hStdInput = nulIn;
    PROCESS_INFORMATION pi{};
    char sleeperLine[] = "ping -n 30 127.0.0.1";
    if (CreateProcessA(nullptr, sleeperLine, nullptr, nullptr, TRUE, 0,
                       nullptr, nullptr, &si, &pi) == 0) {
        std::cerr << "subprocess-streaming: cannot launch sleeper (Windows error "
                  << GetLastError() << ")\n";
        return 1;
    }
    CloseHandle(pi.hThread);
    closeQuiet(nulOut);
    closeQuiet(nulErr);
    closeQuiet(nulIn);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, INFINITE);
    const long long killedNonzero = exitCodeOf(pi.hProcess) != 0 ? 1 : 0;
    CloseHandle(pi.hProcess);

    std::cout << "stdout_bytes=" << stdoutBytes
              << " stderr_bytes=" << stderrBytes
              << " byte_fold=" << byteFold
              << " exit3_count=" << exit3Count
              << " killed_nonzero=" << killedNonzero << "\n";
    return 0;
}
