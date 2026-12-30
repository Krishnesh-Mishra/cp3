#pragma once

// Follow the existing target ISA. Never raise the minimum CPU for a sort.
#if defined(CP3_X86_INTEGER_SORT) && defined(__x86_64__) && defined(__AVX2__) && defined(__POPCNT__)
#define CP3_INTEGER_SORT_AVAILABLE
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace cp3::runtime::detail {
template <class E>
void sortWideIntegers(E* data, std::size_t size, bool descending);

// Timsort is linear on monotone runs. Require local disorder in several
// parts of the input so one noisy prefix cannot opt in an ordered array.
template <class E>
bool hasMixedRuns(const E* data, std::size_t size) {
    if (size < 4096) return false;
    for (const std::size_t offset : {std::size_t{0}, size / 3, size / 2, size - 32}) {
        const auto* p = data + offset;
        unsigned rises = 0, falls = 0;
        for (unsigned i = 1; i < 32; ++i) {
            rises += p[i - 1] < p[i];
            falls += p[i - 1] > p[i];
        }
        if (rises < 5 || falls < 5) return false;
    }
    return true;
}
}  // namespace cp3::runtime::detail
#endif
