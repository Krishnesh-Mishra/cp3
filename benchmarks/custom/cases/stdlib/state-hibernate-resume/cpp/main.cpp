// state-hibernate-resume (cpp entry) -- 40,000 state records hibernate to an
// NDJSON tmpfile and resume, 3 cycles.
//
// Build:  g++ -std=c++20 -O3 -o state-hibernate-resume.exe main.cpp
// Run:    state-hibernate-resume.exe
//
// Same workload, same constants and same output as every other entry. Records
// are Rec values {id, state, hist[24], pending[6]}. Each cycle writes every
// record as one compact JSON line to the fixed working-directory file
// state-hibernate.tmp, drops the in-memory vector, reads the file back,
// parses each line, and advances
// state = (state * 31 + sum(hist) + pending length) % 1000000007.
// The file is removed after each cycle. Prints one integer: the sum of all
// states modulo 1000000007 after 3 cycles.
//
// The C++ standard library has no JSON surface (the json-roundtrip case
// omits this row for that reason), so this entry formats the fixed int-only
// NDJSON line directly and scans the integers back in field order. The bytes
// written and the values parsed are identical to the json.Marshal /
// JSON.stringify lines the other entries produce.

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

static const long long kRecords = 40000;
static const std::size_t kHistN = 24;
static const std::size_t kPendN = 6;
static const long long kCycles = 3;
static const long long kMod = 1000000007;
static const char* kFile = "state-hibernate.tmp";

struct Rec {
    long long id;
    long long state;
    long long hist[24];
    long long pending[6];
};

static std::string line(const Rec& r) {
    std::string out = "{\"id\":";
    out += std::to_string(r.id);
    out += ",\"state\":";
    out += std::to_string(r.state);
    out += ",\"hist\":[";
    for (std::size_t j = 0; j < kHistN; ++j) {
        if (j > 0) out += ",";
        out += std::to_string(r.hist[j]);
    }
    out += "],\"pending\":[";
    for (std::size_t k = 0; k < kPendN; ++k) {
        if (k > 0) out += ",";
        out += std::to_string(r.pending[k]);
    }
    out += "]}";
    return out;
}

// Scan the 32 integers of one fixed-format line in field order:
// id, state, hist[0..24), pending[0..6). Every value this workload emits
// is >= 0, and the keys contain no digits.
static Rec parseLine(const std::string& text) {
    Rec r{};
    long long values[32];
    std::size_t n = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const char c = text[i];
        if (c >= '0' && c <= '9') {
            long long v = 0;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
                v = v * 10 + (text[i] - '0');
                ++i;
            }
            values[n++] = v;
        } else {
            ++i;
        }
    }
    r.id = values[0];
    r.state = values[1];
    for (std::size_t j = 0; j < kHistN; ++j) r.hist[j] = values[2 + j];
    for (std::size_t k = 0; k < kPendN; ++k) r.pending[k] = values[2 + kHistN + k];
    return r;
}

int main() {
    std::vector<Rec> records;
    records.reserve(static_cast<std::size_t>(kRecords));
    for (long long i = 0; i < kRecords; ++i) {
        Rec r{};
        r.id = i;
        r.state = (i * 31 + 7) % kMod;
        for (std::size_t j = 0; j < kHistN; ++j) {
            const long long jj = static_cast<long long>(j);
            r.hist[j] = ((i + 1) * (jj + 3) + 17 * jj + 5) % 100;
        }
        for (std::size_t k = 0; k < kPendN; ++k) {
            const long long kk = static_cast<long long>(k);
            r.pending[k] = ((i + 1) * (kk + 7) + 29 * kk + 3) % 50;
        }
        records.push_back(r);
    }

    for (long long cycle = 0; cycle < kCycles; ++cycle) {
        std::string text;
        text.reserve(records.size() * 200);
        for (const Rec& r : records) {
            text += line(r);
            text += "\n";
        }
        {
            std::ofstream out(kFile, std::ios::binary | std::ios::trunc);
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.close();
            if (!out) {
                std::cerr << "write failed\n";
                return 1;
            }
        }
        std::ifstream in(kFile, std::ios::binary);
        const std::string read((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        if (!in && !in.eof()) {
            std::cerr << "read failed\n";
            return 1;
        }
        in.close();

        std::vector<Rec> next;
        next.reserve(records.size());
        std::size_t start = 0;
        while (start < read.size()) {
            const std::size_t nl = read.find('\n', start);
            const std::size_t end = (nl == std::string::npos) ? read.size() : nl;
            if (end > start) {
                Rec r = parseLine(read.substr(start, end - start));
                long long sumHist = 0;
                for (std::size_t j = 0; j < kHistN; ++j) sumHist += r.hist[j];
                r.state = (r.state * 31 + sumHist +
                           static_cast<long long>(kPendN)) % kMod;
                next.push_back(r);
            }
            if (nl == std::string::npos) break;
            start = nl + 1;
        }
        std::filesystem::remove(kFile);
        records = next;
    }

    long long total = 0;
    for (const Rec& r : records) total = (total + r.state) % kMod;
    std::cout << total << "\n";
    return 0;
}
