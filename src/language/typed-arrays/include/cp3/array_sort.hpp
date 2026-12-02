#pragma once

#include <algorithm>
#include <cmath>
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

template <class E, class Compare = ArraySortLess<E>>
Array<E> arraySort(const Array<E>& array, Compare compare = {}) {
    arraySortRange(array->begin(), array->end(), std::move(compare));
    return array;
}

template <class E, class Compare = ArraySortLess<E>>
Array<E> arrayToSorted(const Array<E>& array, Compare compare = {}) {
    return arraySort(makeArray<E>(std::vector<E>(array->begin(), array->end())),
                     std::move(compare));
}

}  // namespace cp3::runtime
