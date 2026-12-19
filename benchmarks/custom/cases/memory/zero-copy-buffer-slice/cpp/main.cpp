// zero-copy-buffer-slice (cpp entry) -- 5,000,000 std::string_view views of
// length 128 over one 8 MiB buffer; fold first/middle/last byte of each view.
//
// Build:  g++ -std=c++20 -O3 -o zero-copy-buffer-slice.exe main.cpp
// Run:    zero-copy-buffer-slice.exe
//
// The view mechanism is std::string_view: a non-owning pointer+size pair into
// the vector's storage (zero-copy; no bytes are duplicated). The contrast
// case (dsa-array/buffer-copy) builds a fresh owning vector per iteration;
// this case creates only views and reads three bytes.

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string_view>
#include <vector>

static const std::size_t kBig = 8388608; // 8 MiB
static const std::size_t kViews = 5000000;
static const std::size_t kViewLen = 128;
static const long long kMod = 1000000007LL;

int main() {
    std::vector<std::uint8_t> buf(kBig);
    for (std::size_t i = 0; i < kBig; ++i) {
        buf[i] = static_cast<std::uint8_t>(32 + ((i * 31) % 95));
    }

    std::uint32_t state = 123456789;
    long long total = 0;
    const std::uint32_t range = static_cast<std::uint32_t>(kBig - kViewLen + 1);
    for (std::size_t v = 0; v < kViews; ++v) {
        state = state * 1664525u + 1013904223u;
        const std::size_t offset = state % range;
        const std::string_view view(
            reinterpret_cast<const char *>(buf.data() + offset), kViewLen);
        const std::size_t n = view.size();
        total = (total + static_cast<unsigned char>(view[0]) +
                 static_cast<unsigned char>(view[n / 2]) +
                 static_cast<unsigned char>(view[n - 1])) % kMod;
    }

    std::cout << kViews << "\n";
    std::cout << total << "\n";
    return 0;
}
