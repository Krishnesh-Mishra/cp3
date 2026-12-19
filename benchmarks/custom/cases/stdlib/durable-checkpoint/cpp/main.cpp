// durable-checkpoint (cpp entry) -- kill-and-recover checkpointing.
//
// Modes (argv[1]):
//   write    append records 0..COMMIT_FIRST-1 to checkpoint.log in the cwd,
//            one commit per record (append line + flush; on Windows also
//            ::_commit, the CRT fd sync -- C++ stdlib has no fsync), print
//            "READY 10000" (flushed), then block forever.
//   recover  read checkpoint.log, verify seqs are contiguous 0..k-1 and
//            every checksum is valid, append records k..TOTAL-1 with the
//            same commit, then print the final count and fold (two lines).
//
// Record line: seq,value,checksum
//   value    = (seq * 37 + 11) % 10007
//   checksum = (seq * 1009 + value * 917 + 13) % 1000003
// Fold: sum(values over all TOTAL records) % 1000003.

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <io.h>
#endif

static const long long kTotal = 20000;
static const long long kCommitFirst = 10000;
static const long long kPrime = 1000003;
static const char* kLog = "checkpoint.log";
static const char* kTmp = "checkpoint.log.tmp";

static long long value(long long seq) { return (seq * 37 + 11) % 10007; }

static long long checksum(long long seq, long long val) {
    return (seq * 1009 + val * 917 + 13) % kPrime;
}

static std::string line(long long seq) {
    const long long val = value(seq);
    return std::to_string(seq) + "," + std::to_string(val) + "," +
           std::to_string(checksum(seq, val)) + "\n";
}

static void syncFile(std::FILE* f) {
    std::fflush(f);
#ifdef _WIN32
    // No std::fsync exists; _commit is the CRT equivalent (still stdlib
    // CRT, no external dependency). Non-Windows builds flush only.
    ::_commit(::_fileno(f));
#else
    (void)f;
#endif
}

static bool initLog() {
    // Atomic truncate: sync an empty tmp file, then rename it over the
    // log, so the log is never observed half-truncated.
    std::FILE* tmp = std::fopen(kTmp, "w");
    if (!tmp) return false;
    syncFile(tmp);
    if (std::fclose(tmp) != 0) return false;
    std::error_code ec;
    std::filesystem::rename(kTmp, kLog, ec);
    return !ec;
}

static bool commit(std::FILE* f, long long seq) {
    const std::string text = line(seq);
    if (std::fwrite(text.data(), 1, text.size(), f) != text.size()) return false;
    syncFile(f);
    return !std::ferror(f);
}

static bool parseLine(const std::string& raw, long long& seq, long long& val, long long& chk) {
    std::stringstream ss(raw);
    std::string a, b, c, extra;
    if (!std::getline(ss, a, ',') || !std::getline(ss, b, ',') || !std::getline(ss, c)) return false;
    if (std::getline(ss, extra)) return false;
    try {
        std::size_t used = 0;
        seq = std::stoll(a, &used);
        if (used != a.size()) return false;
        val = std::stoll(b, &used);
        if (used != b.size()) return false;
        chk = std::stoll(c, &used);
        if (used != c.size()) return false;
    } catch (...) {
        return false;
    }
    return true;
}

static std::string trim(const std::string& s) {
    const std::size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const std::size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

int main(int argc, char** argv) {
    if (argc < 2 || (std::string(argv[1]) != "write" && std::string(argv[1]) != "recover")) {
        std::cerr << "usage: durable-checkpoint write|recover\n";
        return 2;
    }
    if (std::string(argv[1]) == "write") {
        if (!initLog()) {
            std::cerr << "init failed\n";
            return 1;
        }
        std::FILE* f = std::fopen(kLog, "a");
        if (!f) {
            std::cerr << "open failed\n";
            return 1;
        }
        for (long long seq = 0; seq < kCommitFirst; ++seq) {
            if (!commit(f, seq)) {
                std::cerr << "commit failed at seq " << seq << "\n";
                std::fclose(f);
                return 1;
            }
        }
        std::cout << "READY " << kCommitFirst << std::endl;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(3600));
        }
    }

    long long fold = 0;
    long long count = 0;
    {
        std::ifstream in(kLog);
        std::string raw;
        while (std::getline(in, raw)) {
            const std::string trimmed = trim(raw);
            if (trimmed.empty()) continue;
            long long seq = 0, val = 0, chk = 0;
            if (!parseLine(trimmed, seq, val, chk)) {
                std::cerr << "bad record: " << trimmed << "\n";
                return 1;
            }
            if (seq != count) {
                std::cerr << "seq gap: expected " << count << ", got " << seq << "\n";
                return 1;
            }
            if (val != value(seq) || chk != checksum(seq, val)) {
                std::cerr << "checksum mismatch at seq " << seq << "\n";
                return 1;
            }
            fold = (fold + val) % kPrime;
            ++count;
        }
    }
    if (count > kTotal) {
        std::cerr << "log has " << count << " records, more than TOTAL=" << kTotal << "\n";
        return 1;
    }
    std::FILE* f = std::fopen(kLog, "a");
    if (!f) {
        std::cerr << "open failed\n";
        return 1;
    }
    for (long long seq = count; seq < kTotal; ++seq) {
        if (!commit(f, seq)) {
            std::cerr << "commit failed at seq " << seq << "\n";
            std::fclose(f);
            return 1;
        }
        fold = (fold + value(seq)) % kPrime;
    }
    syncFile(f);
    std::fclose(f);
    std::cout << kTotal << "\n" << fold << "\n";
    return 0;
}
