// binary-serialization (cpp entry) -- generate 80,000 records, encode them
// two-pass into one exact-size vector<uint8_t> (memcpy of bit patterns,
// little-endian shifts), decode sequentially verifying every field
// (floats by raw bits), and fold.
//
// Build:  g++ -std=c++20 -O3 -o binary-serialization.exe main.cpp
// Run:    binary-serialization.exe
// Format (LE): u32le count; per record u8 flags (bit0 hasOpt, bits1-3
// tagCount), i32le id, f64le score, u16le nameLen + name bytes, per tag
// u16le len + bytes, optional f64le optScore.

#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

static const std::size_t kRecords = 80000;
static const long long kMod = 1000000007LL;
static const long long kModSmall = 1000003LL;

struct Rec {
    std::int32_t id;
    double score;
    std::string name;
    std::vector<std::string> tags;
    bool hasOpt;
    double opt;
};

static void put_u16(std::vector<std::uint8_t> &buf, std::size_t pos, std::uint16_t v) {
    buf[pos] = static_cast<std::uint8_t>(v & 0xFF);
    buf[pos + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
}

static void put_u32(std::vector<std::uint8_t> &buf, std::size_t pos, std::uint32_t v) {
    for (int k = 0; k < 4; ++k) {
        buf[pos + k] = static_cast<std::uint8_t>((v >> (8 * k)) & 0xFF);
    }
}

static void put_u64(std::vector<std::uint8_t> &buf, std::size_t pos, std::uint64_t v) {
    for (int k = 0; k < 8; ++k) {
        buf[pos + k] = static_cast<std::uint8_t>((v >> (8 * k)) & 0xFF);
    }
}

static void put_f64(std::vector<std::uint8_t> &buf, std::size_t pos, double x) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &x, 8);
    put_u64(buf, pos, bits);
}

static std::uint16_t get_u16(const std::vector<std::uint8_t> &buf, std::size_t pos) {
    return static_cast<std::uint16_t>(buf[pos] | (buf[pos + 1] << 8));
}

static std::uint32_t get_u32(const std::vector<std::uint8_t> &buf, std::size_t pos) {
    std::uint32_t v = 0;
    for (int k = 0; k < 4; ++k) {
        v |= static_cast<std::uint32_t>(buf[pos + k]) << (8 * k);
    }
    return v;
}

static std::uint64_t get_u64(const std::vector<std::uint8_t> &buf, std::size_t pos) {
    std::uint64_t v = 0;
    for (int k = 0; k < 8; ++k) {
        v |= static_cast<std::uint64_t>(buf[pos + k]) << (8 * k);
    }
    return v;
}

static long long fold_bits(long long h, std::uint64_t bits) {
    const long long lo = static_cast<long long>(bits & 0xFFFFFFFFULL);
    const long long hi = static_cast<long long>((bits >> 32) & 0xFFFFFFFFULL);
    return (h * 31 + lo % kModSmall + hi % kModSmall) % kMod;
}

int main() {
    std::vector<Rec> records;
    records.reserve(kRecords);
    for (std::size_t i = 0; i < kRecords; ++i) {
        Rec r;
        r.id = static_cast<std::int32_t>(i);
        r.score = static_cast<double>((i * 37) % 100000) / 1000.0;
        r.name = "rec-" + std::to_string(i);
        for (std::size_t t = 0; t < i % 5; ++t) {
            r.tags.push_back("t" + std::to_string(t));
        }
        r.hasOpt = i % 3 == 0;
        r.opt = r.hasOpt ? static_cast<double>((i * 53) % 10000) / 1000.0 : 0.0;
        records.push_back(std::move(r));
    }

    std::size_t size = 4;
    for (const Rec &r : records) {
        size += 1 + 4 + 8 + 2 + r.name.size();
        for (const std::string &tag : r.tags) {
            size += 2 + tag.size();
        }
        if (r.hasOpt) {
            size += 8;
        }
    }

    std::vector<std::uint8_t> buf(size);
    std::size_t pos = 0;
    put_u32(buf, pos, static_cast<std::uint32_t>(kRecords));
    pos += 4;
    for (const Rec &r : records) {
        const std::uint8_t flags = static_cast<std::uint8_t>(
            (r.hasOpt ? 1 : 0) | (static_cast<unsigned>(r.tags.size()) << 1));
        buf[pos] = flags;
        pos += 1;
        std::uint32_t id_bits = 0;
        std::memcpy(&id_bits, &r.id, 4);
        put_u32(buf, pos, id_bits);
        pos += 4;
        put_f64(buf, pos, r.score);
        pos += 8;
        put_u16(buf, pos, static_cast<std::uint16_t>(r.name.size()));
        pos += 2;
        std::memcpy(buf.data() + pos, r.name.data(), r.name.size());
        pos += r.name.size();
        for (const std::string &tag : r.tags) {
            put_u16(buf, pos, static_cast<std::uint16_t>(tag.size()));
            pos += 2;
            std::memcpy(buf.data() + pos, tag.data(), tag.size());
            pos += tag.size();
        }
        if (r.hasOpt) {
            put_f64(buf, pos, r.opt);
            pos += 8;
        }
    }
    if (pos != size) {
        std::cerr << "encode length mismatch\n";
        return 1;
    }

    const long long encodedLength = static_cast<long long>(buf.size());
    long long idSum = 0;
    long long bitsFold = 0;
    long long nameHash = 0;

    pos = 0;
    if (get_u32(buf, pos) != kRecords) {
        std::cerr << "count mismatch\n";
        return 1;
    }
    pos += 4;
    for (const Rec &r : records) {
        const std::uint8_t wantFlags = static_cast<std::uint8_t>(
            (r.hasOpt ? 1 : 0) | (static_cast<unsigned>(r.tags.size()) << 1));
        if (buf[pos] != wantFlags) {
            std::cerr << "flags mismatch\n";
            return 1;
        }
        pos += 1;
        const std::uint32_t idBits = get_u32(buf, pos);
        pos += 4;
        std::int32_t id = 0;
        std::memcpy(&id, &idBits, 4);
        if (id != r.id) {
            std::cerr << "id mismatch\n";
            return 1;
        }
        idSum = (idSum + id) % kMod;
        const std::uint64_t bits = get_u64(buf, pos);
        pos += 8;
        std::uint64_t wantBits = 0;
        std::memcpy(&wantBits, &r.score, 8);
        if (bits != wantBits) {
            std::cerr << "score bits mismatch\n";
            return 1;
        }
        bitsFold = fold_bits(bitsFold, bits);
        const std::size_t nameLen = get_u16(buf, pos);
        pos += 2;
        if (nameLen != r.name.size()) {
            std::cerr << "name len mismatch\n";
            return 1;
        }
        for (std::size_t k = 0; k < nameLen; ++k) {
            if (buf[pos] != static_cast<std::uint8_t>(r.name[k])) {
                std::cerr << "name byte mismatch\n";
                return 1;
            }
            nameHash = (nameHash * 31 + buf[pos]) % kModSmall;
            pos += 1;
        }
        for (const std::string &tag : r.tags) {
            const std::size_t tagLen = get_u16(buf, pos);
            pos += 2;
            if (tagLen != tag.size()) {
                std::cerr << "tag len mismatch\n";
                return 1;
            }
            for (std::size_t k = 0; k < tagLen; ++k) {
                if (buf[pos] != static_cast<std::uint8_t>(tag[k])) {
                    std::cerr << "tag byte mismatch\n";
                    return 1;
                }
                nameHash = (nameHash * 31 + buf[pos]) % kModSmall;
                pos += 1;
            }
        }
        if (r.hasOpt) {
            const std::uint64_t obits = get_u64(buf, pos);
            pos += 8;
            std::uint64_t wantObits = 0;
            std::memcpy(&wantObits, &r.opt, 8);
            if (obits != wantObits) {
                std::cerr << "opt bits mismatch\n";
                return 1;
            }
            bitsFold = fold_bits(bitsFold, obits);
        }
    }
    if (pos != buf.size()) {
        std::cerr << "decode length mismatch\n";
        return 1;
    }

    std::cout << encodedLength << "\n";
    std::cout << idSum << "\n";
    std::cout << bitsFold << "\n";
    std::cout << nameHash << "\n";
    return 0;
}
