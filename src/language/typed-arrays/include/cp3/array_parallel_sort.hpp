#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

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
        const std::size_t concurrency =
            static_cast<std::size_t>(tbb::this_task_arena::max_concurrency());
        const std::size_t chunks =
            std::min(size / minChunkSize, concurrency);
        if (chunks < 2) {
            arraySortRange(array->begin(), array->end(), std::move(compare));
            return array;
        }

        // One auxiliary buffer serves every merge level. Levels ping-pong
        // between the array and aux (each level reads one buffer and writes
        // the other), so merging is O(n) moves with no rotations. Allocating
        // before the chunk sorts means a bad_alloc here leaves the input
        // untouched.
        std::vector<E> aux(size);
        E* const primary = array->data();
        E* const auxData = aux.data();

        const auto begin = array->begin();
        const std::size_t chunkSize = size / chunks + (size % chunks != 0);
        const auto boundary = [=](std::size_t chunk) {
            return begin + std::min(size, chunk * chunkSize);
        };
        tbb::parallel_for(std::size_t{0}, chunks, [&](std::size_t chunk) {
            arraySortRange(boundary(chunk), boundary(chunk + 1), compare);
        });

        const auto boundaryIndex = [=](std::size_t chunk) {
            return std::min(size, std::min(chunk, chunks) * chunkSize);
        };

        E* src = primary;
        E* dst = auxData;
        for (std::size_t width = 1; width < chunks; width *= 2) {
            const std::size_t pairs = (chunks + width - 1) / (2 * width);
            // A leftover run with no partner still has to be copied to dst
            // (inplace_merge left it in place); model it as an extra pair
            // whose right run is empty, so its copy splits like any merge.
            const bool hasTail = pairs * 2 * width < chunks;
            const std::size_t taskPairs = pairs + (hasTail ? 1 : 0);
            // Split every pair into merge-path segments so even the final
            // single-pair level uses the whole arena. Segments are cut by
            // output diagonal; each task binary-searches its two cuts
            // (co-rank) and serially merges only its slice. The segment
            // count targets ~4 tasks per thread, but never so many that a
            // slice falls below a 1024-element grain.
            constexpr std::size_t minSegmentSize = 1024;
            const std::size_t fullPairSize = boundaryIndex(2 * width);
            const std::size_t segmentsByGrain = std::max<std::size_t>(
                1, (fullPairSize + minSegmentSize - 1) / minSegmentSize);
            const std::size_t segmentsByConcurrency = std::max<std::size_t>(
                1, (4 * concurrency + taskPairs - 1) / taskPairs);
            const std::size_t segmentsPerPair =
                std::min(segmentsByGrain, segmentsByConcurrency);
            const std::size_t tasks = taskPairs * segmentsPerPair;
            tbb::parallel_for(std::size_t{0}, tasks, [&](std::size_t task) {
                // Per-task copy, as with the chunk sorts above: the shared
                // `compare` itself is only read (to copy) concurrently.
                auto cmp = compare;
                const std::size_t pair = task / segmentsPerPair;
                const std::size_t segment = task % segmentsPerPair;
                const std::size_t firstChunk = pair * 2 * width;
                const std::size_t pairLo = boundaryIndex(firstChunk);
                const std::size_t pairMid = boundaryIndex(firstChunk + width);
                const std::size_t pairHi =
                    boundaryIndex(firstChunk + 2 * width);
                const E* const leftRun = src + pairLo;
                const E* const rightRun = src + pairMid;
                const std::size_t leftSize = pairMid - pairLo;
                const std::size_t rightSize = pairHi - pairMid;
                const std::size_t pairSize = leftSize + rightSize;
                // floor(pairSize * i / segmentsPerPair) without overflow.
                const auto diagonal = [&](std::size_t segmentIndex) {
                    const std::size_t whole = pairSize / segmentsPerPair;
                    const std::size_t remainder = pairSize % segmentsPerPair;
                    return whole * segmentIndex +
                           remainder * segmentIndex / segmentsPerPair;
                };
                // Co-rank: the smallest left cut whose preceding right
                // element is strictly less than the next left element.
                // `!cmp(right, left)` means the left element precedes (or
                // ties) the right one, so ties stay in the left run - the
                // same left-wins rule the serial merge below applies, which
                // is exactly stable_sort order. The first cut satisfying
                // this also satisfies the mirrored condition (the previous
                // cut violated this one, or the low edge makes it vacuous),
                // so the slice boundaries tile both runs exactly.
                const auto coRank = [&](std::size_t diagonalPos) {
                    std::size_t loCut =
                        diagonalPos > rightSize ? diagonalPos - rightSize : 0;
                    std::size_t hiCut = std::min(diagonalPos, leftSize);
                    while (loCut < hiCut) {
                        const std::size_t leftCut =
                            loCut + (hiCut - loCut) / 2;
                        const std::size_t rightCut = diagonalPos - leftCut;
                        if (rightCut > 0 && leftCut < leftSize &&
                            !cmp(rightRun[rightCut - 1], leftRun[leftCut])) {
                            loCut = leftCut + 1;
                        } else {
                            hiCut = leftCut;
                        }
                    }
                    return loCut;
                };
                const std::size_t firstDiagonal = diagonal(segment);
                const std::size_t lastDiagonal = diagonal(segment + 1);
                std::size_t leftPos = coRank(firstDiagonal);
                std::size_t rightPos = firstDiagonal - leftPos;
                const std::size_t leftEnd = coRank(lastDiagonal);
                const std::size_t rightEnd = lastDiagonal - leftEnd;
                E* out = dst + pairLo + firstDiagonal;
                while (leftPos < leftEnd && rightPos < rightEnd) {
                    if (cmp(rightRun[rightPos], leftRun[leftPos])) {
                        *out++ = std::move(rightRun[rightPos++]);
                    } else {
                        *out++ = std::move(leftRun[leftPos++]);
                    }
                }
                while (leftPos < leftEnd) {
                    *out++ = std::move(leftRun[leftPos++]);
                }
                while (rightPos < rightEnd) {
                    *out++ = std::move(rightRun[rightPos++]);
                }
            });
            std::swap(src, dst);
        }
        if (src != primary) {
            // An odd number of levels leaves the result in aux.
            tbb::parallel_for(std::size_t{0}, size, [&](std::size_t index) {
                primary[index] = std::move(auxData[index]);
            });
        }
        return array;
    }
}

}  // namespace cp3::runtime
