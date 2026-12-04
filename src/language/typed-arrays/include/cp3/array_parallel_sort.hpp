#pragma once

#include <cstddef>

#include <tbb/parallel_for.h>
#include <tbb/task_arena.h>

#include "cp3/array_sort.hpp"

namespace cp3::runtime {

template <class E, class Compare = ArraySortLess<E>>
Array<E> arrayParallelSort(const Array<E>& array, Compare compare = {}) {
    // vector<bool> packs separate elements into shared storage words. Also
    // keep reference and composite types on the calling thread.
    if constexpr ((!std::is_scalar_v<E> && !std::is_same_v<E, std::string>) ||
                  std::is_same_v<E, bool>) {
        return arraySort(array, std::move(compare));
    } else {
        if (tryArrayCountingSort<E, Compare>(array)) return array;
        constexpr std::size_t minChunkSize = 8192;
        const std::size_t size = array->size();
        const std::size_t chunks = std::min(
            size / minChunkSize,
            static_cast<std::size_t>(tbb::this_task_arena::max_concurrency()));
        if (chunks < 2) {
            arraySortRange(array->begin(), array->end(), std::move(compare));
            return array;
        }

        const auto begin = array->begin();
        const std::size_t chunkSize = size / chunks + (size % chunks != 0);
        const auto boundary = [=](std::size_t chunk) {
            return begin + std::min(size, chunk * chunkSize);
        };
        tbb::parallel_for(std::size_t{0}, chunks, [&](std::size_t chunk) {
            arraySortRange(boundary(chunk), boundary(chunk + 1), compare);
        });
        for (std::size_t width = 1; width < chunks; width *= 2) {
            const std::size_t pairs = (chunks + width - 1) / (2 * width);
            tbb::parallel_for(std::size_t{0}, pairs, [&](std::size_t pair) {
                const std::size_t first = pair * 2 * width;
                std::inplace_merge(boundary(first), boundary(first + width),
                                   boundary(std::min(chunks, first + 2 * width)),
                                   compare);
            });
        }
        return array;
    }
}

}  // namespace cp3::runtime
