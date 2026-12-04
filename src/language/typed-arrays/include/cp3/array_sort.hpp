#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <type_traits>
#include <utility>
#include <vector>

#include "cp3/core/value.hpp"
// gfx::timsort, MIT, upstream commit 3f5ebd06264297b8a754ac14b2ba9bad85b8c651.
#include "cp3/third_party/timsort.hpp"

namespace cp3::runtime {

template <class E>
struct ArraySortLess {
    bool operator()(const E& left, const E& right) const {
        if constexpr (std::is_floating_point_v<E>) {
            // Place NaNs after all ordered values and keep NaNs tied.
            if (std::isnan(right)) return !std::isnan(left);
            if (std::isnan(left)) return false;
        }
        return left < right;
    }
};

template <class Iterator, class Compare>
void arraySortRange(Iterator begin, Iterator end, Compare compare) {
    if constexpr (std::sortable<Iterator, Compare>) {
        gfx::timsort(begin, end, std::move(compare));
    } else {
        // C++20 vector<bool> proxy references do not satisfy std::sortable.
        std::stable_sort(begin, end, std::move(compare));
    }
}

// For ordinary integral ordering, equal values have identical representations.
// A bounded counting pass can regenerate them in order without changing
// observable ties. Leave the input untouched if a value falls outside the band.
template <class E, class Compare>
bool tryArrayCountingSort(const Array<E>& array) {
    constexpr bool ascending = std::is_same_v<Compare, ArraySortLess<E>>;
    constexpr bool descending = std::is_same_v<Compare, std::greater<E>>;
    if constexpr (std::is_integral_v<E> && !std::is_same_v<E, bool> &&
                  sizeof(E) <= sizeof(std::int32_t) && (ascending || descending)) {
        if (array->size() < 2048) return false;
        constexpr std::size_t bucketCount = 512;
        const auto lowest = static_cast<std::int64_t>(array->front()) -
                            static_cast<std::int64_t>(bucketCount / 2);
        std::array<std::size_t, bucketCount> counts{};
        for (const E value : *array) {
            const auto bucket = static_cast<std::uint64_t>(
                static_cast<std::int64_t>(value) - lowest);
            if (bucket >= counts.size()) return false;
            ++counts[bucket];
        }
        auto dst = array->begin();
        for (std::size_t i = 0; i < counts.size(); ++i) {
            const auto bucket = ascending ? i : counts.size() - 1 - i;
            if (counts[bucket] == 0) continue;
            const auto value = static_cast<E>(lowest + static_cast<std::int64_t>(bucket));
            dst = std::fill_n(dst, counts[bucket], value);
        }
        return true;
    }
    return false;
}

template <class E, class Compare = ArraySortLess<E>>
Array<E> arraySort(const Array<E>& array, Compare compare = {}) {
    if (!tryArrayCountingSort<E, Compare>(array)) {
        arraySortRange(array->begin(), array->end(), std::move(compare));
    }
    return array;
}

template <class E, class Compare = ArraySortLess<E>>
Array<E> arrayToSorted(const Array<E>& array, Compare compare = {}) {
    return arraySort(makeArray<E>(*array), std::move(compare));
}

}  // namespace cp3::runtime
