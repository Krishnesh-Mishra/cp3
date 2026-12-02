#pragma once

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

#if defined(_WIN32)
#  include <windows.h>
#else
#  include <cerrno>
#  include <fcntl.h>
#  include <sys/file.h>
#  include <sys/stat.h>
#  include <unistd.h>
#endif

namespace cp3::cli::detail {

// A build holds a slot only while its native tool is running. The OS releases
// ownership if cp3c exits, including after a forced termination.
class CompileSlot {
public:
    CompileSlot() {
        const auto& pool = sharedPool();
        if (pool.slots == 0) return;
        for (;;) {
            bool busy = false;
            for (unsigned index = 0; index < pool.slots; ++index) {
#if defined(_WIN32)
                const auto name = L"Local\\cp3-build-slot-v1-" + std::to_wstring(index);
                HANDLE mutex = CreateMutexW(nullptr, FALSE, name.c_str());
                if (!mutex) continue;
                const DWORD status = WaitForSingleObject(mutex, 0);
                if (status == WAIT_OBJECT_0 || status == WAIT_ABANDONED) {
                    mutex_ = mutex;
                    return;
                }
                busy |= status == WAIT_TIMEOUT;
                CloseHandle(mutex);
#else
                const auto path = pool.directory / std::to_string(index);
                const int file = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC |
                                                    O_NOFOLLOW, 0600);
                if (file < 0) continue;
                if (flock(file, LOCK_EX | LOCK_NB) == 0) {
                    file_ = file;
                    return;
                }
                busy |= errno == EWOULDBLOCK || errno == EINTR;
                close(file);
#endif
            }
            if (!busy) return;  // Proceed if the slot mechanism is unavailable.
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    }

    ~CompileSlot() {
#if defined(_WIN32)
        if (mutex_) {
            ReleaseMutex(mutex_);
            CloseHandle(mutex_);
        }
#else
        if (file_ >= 0) close(file_);
#endif
    }

    CompileSlot(const CompileSlot&) = delete;
    CompileSlot& operator=(const CompileSlot&) = delete;

private:
    struct Pool {
        unsigned slots;
#if !defined(_WIN32)
        std::filesystem::path directory;
#endif
    };

    static Pool makePool() {
        unsigned slots = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
        if (const char* setting = std::getenv("CP3C_BUILD_SLOTS")) {
            char* end = nullptr;
            const unsigned long limit = std::strtoul(setting, &end, 10);
            if (end != setting && *end == '\0' && limit <= 256) {
                slots = static_cast<unsigned>(limit);
            }
        }
#if defined(_WIN32)
        return {slots};
#else
        if (slots == 0) return {0, {}};
        // TMPDIR can differ by project. Use the same lock pool for this UID.
        const auto directory = std::filesystem::path("/tmp") /
                               ("cp3-build-slots-v2-" + std::to_string(geteuid()));
        if (mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST) return {0, {}};
        struct stat info{};
        if (lstat(directory.c_str(), &info) != 0 || !S_ISDIR(info.st_mode) ||
            info.st_uid != geteuid() || (info.st_mode & 077) != 0) return {0, {}};
        return {slots, directory};
#endif
    }

    static const Pool& sharedPool() {
        static const Pool pool = makePool();
        return pool;
    }

#if defined(_WIN32)
    HANDLE mutex_ = nullptr;
#else
    int file_ = -1;
#endif
};

}  // namespace cp3::cli::detail
