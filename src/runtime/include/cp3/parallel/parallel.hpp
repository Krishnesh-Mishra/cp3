// =============================================================================
// cp3/parallel/parallel.hpp - runtime support for `parallel.for` / `parallel.reduce` /
// `parallel.run` (docs/language-spec/13-concurrency-...).
//
// OWNERSHIP: runtime module. Part of the generated-code ABI.
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT
// -----------------------------------------------------------------------------
//   cp3 `parallel.for(0..n, (i) => body)`
//        -> `::cp3::runtime::parallelFor(0, n, [](std::int64_t i) { body })`
//   cp3 `parallel.reduce(0..n, init, (acc, i) => acc)`
//        -> with a synthesized combine op:
//           `::cp3::runtime::parallelReduce(0, n, init, body, [](Acc a, Acc b){...})`
//        -> for the exact native-integer `acc + rhs` form:
//           `::cp3::runtime::parallelReduceIntegerAdd(0, n, init, rhsBody)`
//        -> without one (sequential, still correct):
//           `::cp3::runtime::parallelReduce(0, n, init, body)`
//   cp3 `parallel.run(f1, f2, f3)`
//        -> `::cp3::runtime::parallelRun(f1, f2, f3)`  (`std::array<R, 3>`)
//
// -----------------------------------------------------------------------------
// SEMANTICS (spec §13)
// -----------------------------------------------------------------------------
//   * `parallel.*` is SYNCHRONOUS: these functions block until every closure has
//     finished, which is exactly why captured values may be borrowed.
//   * Closures capture raw, NON-OWNING borrows (spec §13 Rule 1): the runtime
//     never takes a reference-counted handle of anything a closure captured.
//     Generated lambdas capture by reference/pointer; the synchronous contract
//     makes that safe.
//   * The one allowed write is through `parallel.for`'s own loop index
//     (disjoint by construction) - a codegen/sema rule, invisible here.
//   * Results combine DETERMINISTICALLY: each chunk writes its own slot, and
//     the slots are combined in chunk-index order on the calling thread, so
//     the result does not depend on the unordered task schedule.
//   * Backed by the vendored oneTBB scheduler (spec names TBB; the hand-rolled
//     std::thread pool is gone). Only src/runtime/src/parallel/parallel.cpp
//     references oneTBB; this header stays TBB-free so the generated-code ABI
//     is unchanged. `parallel.*` is still synchronous, the nested-region rule
//     (an inner `parallel.*` runs inline on the calling thread) is preserved,
//     and a `parallel.reduce` combines its chunk slots in chunk-index order on
//     the calling thread exactly as before - floating-point results are
//     bit-identical to the previous pool (no reassociation anywhere).
// =============================================================================
#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "cp3/core/runtime.hpp"
#include "cp3/core/checked.hpp"

namespace cp3::runtime {

namespace detail {

// Number of chunks to split a range of `total` elements into (scheduler
// concurrency capped by the element count; at least 1).
std::size_t parallelChunkCount(std::uint64_t total);

// The first element of chunk `chunk` for a range of `total` elements starting
// at `begin`. The split is balanced (the first `total % chunks` chunks get one
// extra element) and never forms the overflowing `total * chunk` product the
// old floor split used.
std::int64_t parallelChunkBoundary(std::int64_t begin, std::uint64_t total,
                                   std::size_t chunk, std::size_t chunks);

// True while an accumulator is still an exact integer strictly below 2^53.
// At the boundary the next integer is unrepresentable, so the chunked path
// abandons its work and reruns sequentially. The chunked overload is only
// emitted for bodies codegen proved pure, so re-running is observationally
// identical to the single-threaded loop.
template <class T>
bool parallelExactAccumulator(T value) {
    static_assert(std::is_floating_point_v<T>,
                  "the chunked reduce guard is defined for floating accumulators");
    constexpr double kExactIntegerLimit = 9007199254740992.0;  // 2^53
    // The magnitude test also rejects NaN and infinities. Inside the bound the
    // value fits int64, so the round trip proves it is integral.
    if (!(std::fabs(value) < kExactIntegerLimit)) return false;
    return static_cast<double>(static_cast<std::int64_t>(value)) == value;
}

// A checked exact integer (parallelExactAccumulator passed) as int64.
inline std::int64_t parallelExactInt(double value) noexcept {
    return static_cast<std::int64_t>(value);
}

inline std::int64_t parallelExactAbsInt(double value) noexcept {
    const std::int64_t v = parallelExactInt(value);
    return v < 0 ? -v : v;
}

// The addition-fold proof. `total` is the exact ordered-combine prefix, and
// `lo`/`hi` are the chunk-local accumulator extrema. The sequential fold at
// this chunk visits `total + prefix` for every local prefix, so both extrema
// must stay strictly inside 2^53; then every sequential addition is exact and
// the chunked result equals the left-to-right double loop bit for bit.
// Two exact integers below 2^53 sum below 2^54, so int64 cannot overflow.
inline bool parallelAddPrefixFits(double total, double lo, double hi) noexcept {
    constexpr std::int64_t kExactIntegerLimit = 9007199254740992LL;  // 2^53
    const std::int64_t t = parallelExactInt(total);
    const std::int64_t l = parallelExactInt(lo);
    const std::int64_t h = parallelExactInt(hi);
    return t + l > -kExactIntegerLimit && t + l < kExactIntegerLimit &&
           t + h > -kExactIntegerLimit && t + h < kExactIntegerLimit;
}

// The multiplication-fold proof: if the ordered prefix magnitude times the
// largest chunk-local magnitude stays below 2^53, every sequential product is
// exact. Division avoids the overflowing intermediate product.
inline bool parallelMultiplyPrefixFits(std::int64_t totalAbs,
                                       std::int64_t chunkAbs) noexcept {
    constexpr std::int64_t kExactIntegerLimit = 9007199254740992LL;  // 2^53
    if (chunkAbs == 0) return true;
    return totalAbs <= (kExactIntegerLimit - 1) / chunkAbs;
}

// The integer-addition prefix proof: true when the exact sum `a + b` is
// representable in T. The caller applies it to the ordered prefix and each
// chunk's local extrema, which covers every intermediate of the sequential
// left-to-right fold. Written without the overflowing intermediate.
template <class T>
bool parallelIntegerSumFits(T a, T b) noexcept {
    static_assert(std::is_integral_v<T>,
                  "the exact integer reduce folds an integer accumulator");
    if constexpr (std::is_signed_v<T>) {
        if (b > 0) return a <= std::numeric_limits<T>::max() - b;
        return a >= std::numeric_limits<T>::min() - b;
    } else {
        return a <= std::numeric_limits<T>::max() - b;
    }
}

// Run `chunk(c)` for every c in [0, chunkCount) on the oneTBB scheduler, then
// block until all of them have finished. `chunk` is borrowed for the duration
// of the call. If an exception escapes a chunk, oneTBB captures it, cancels
// the rest of the region, and rethrows it on the calling thread; this
// function then terminates the process with it, which is what the previous
// pool's uncaught-on-a-worker exception flow led to. The erased entry point
// is the bridge into the TBB translation unit (this header stays TBB-free);
// the templated front end below keeps single-chunk calls on the calling
// thread with no `std::function` construction at all.
void parallelChunksErased(std::size_t chunkCount,
                          const std::function<void(std::size_t)>& chunk);

template <class F>
void parallelChunks(std::size_t chunkCount, F&& chunk) {
    if (chunkCount <= 1) {
        for (std::size_t c = 0; c < chunkCount; ++c) {
            chunk(c);
        }
        return;
    }
    parallelChunksErased(
        chunkCount, std::function<void(std::size_t)>(std::forward<F>(chunk)));
}

// Run every task to completion before returning (the parallel.run path).
void parallelRunAll(const std::vector<std::function<void()>>& tasks);

// Build and run one task per callable, storing each result in `results`.
// The dispatch is a compile-time fold over the callables (the arity of
// `parallel.run` is small, so the per-task index comparisons are noise):
// no per-task `std::function` and no task vector is built.
template <class R, class Tuple, std::size_t... I>
void parallelInvokeAll(std::array<R, sizeof...(I)>& results, Tuple& tuple,
                       std::index_sequence<I...>) {
    parallelChunks(sizeof...(I), [&](std::size_t c) {
        ([&] {
            if (c == I) {
                if constexpr (std::is_void_v<R>) {
                    std::get<I>(tuple)();
                } else {
                    results[I] = std::get<I>(tuple)();
                }
            }
        }(),
         ...);
    });
}

}  // namespace detail

// ---------------------------------------------------------------------------
// parallel.for(range, body)  - `body(i)`
// ---------------------------------------------------------------------------
template <class F>
void parallelFor(std::int64_t begin, std::int64_t end, F body) {
    if (end <= begin) {
        return;
    }
    const std::uint64_t total =
        static_cast<std::uint64_t>(end) - static_cast<std::uint64_t>(begin);
    const std::size_t chunks = detail::parallelChunkCount(total);
    detail::parallelChunks(chunks, [&](std::size_t c) {
        const std::int64_t lo =
            detail::parallelChunkBoundary(begin, total, c, chunks);
        const std::int64_t hi =
            detail::parallelChunkBoundary(begin, total, c + 1, chunks);
        for (std::int64_t i = lo; i < hi; ++i) {
            body(i);
        }
    });
}

// ---------------------------------------------------------------------------
// parallel.reduce(range, init, body)  - exact sequential semantics.
//
// This is the safe fallback when codegen cannot synthesize a combine op: the
// result is exactly what a plain left-to-right loop would produce. Still
// deterministic, just not parallel.
// ---------------------------------------------------------------------------
template <class Acc, class F>
Acc parallelReduce(std::int64_t begin, std::int64_t end, Acc init, F body) {
    Acc acc = std::move(init);
    for (std::int64_t i = begin; i < end; ++i) {
        acc = body(acc, i);
    }
    return acc;
}

// ---------------------------------------------------------------------------
// parallel.reduce(range, init, body, combine)  - chunked + ordered combine.
//
// Each chunk folds `body` privately from `init`; chunk results are then
// combined left-to-right with `combine` on the calling thread. The task
// schedule is unordered, so codegen only passes this form when the body is
// proven pure and integer exact (integer addition/multiplication) or an exact
// associative max/min shape. Deterministic by construction.
//
// Exactness at the 2^53 boundary is enforced at run time: if any chunk
// accumulator or combined partial is non-finite, fractional, or not strictly
// below 2^53, every chunk's work is discarded and the call reruns through the
// sequential overload. Purity is what makes that rerun unobservable.
//
// The guard also proves the *sequential* prefix order, which differs from the
// chunk order: a chunk starts from `init` while the sequential fold enters it
// with the running total. For `+` the chunk-local accumulator extrema are
// checked offset by that total; for `*` the prefix magnitude is checked against
// the chunk's largest local magnitude. Either check failing reruns sequentially.
// Without it, large positive values in one chunk and a cancellation in the
// next can make the chunked sum exact while the sequential double fold rounded.
// ---------------------------------------------------------------------------
enum class ParallelCombineKind { Add, Multiply, Max };

namespace detail {

// Per-chunk evidence for the prefix guard. `slots` holds each chunk's folded
// accumulator; the other vectors hold the local extrema/magnitudes the runtime
// needs to prove the sequential prefix order exact. Only the fields for `Kind`
// are allocated. Each entry sits on its own cache line: chunk threads write
// disjoint entries concurrently, and adjacent unpadded slots would ping-pong
// the line between cores (false sharing) for the whole region.
template <class T>
struct alignas(64) PaddedSlot {
    T value{};
};

template <class Acc>
struct ParallelChunkProofs {
    std::vector<PaddedSlot<Acc>> slots;
    std::vector<PaddedSlot<Acc>> low;
    std::vector<PaddedSlot<Acc>> high;
    std::vector<PaddedSlot<std::int64_t>> magnitude;
    std::atomic<bool> exact{true};
};

// Fold every chunk privately from `init`, recording the exactness evidence.
// On any non-exact local accumulator the whole chunked attempt is abandoned
// (the caller reruns the sequential overlay, which is observationally
// identical because codegen proved the body pure).
template <ParallelCombineKind Kind, class Acc, class F>
void parallelChunkedPass(std::int64_t begin, std::int64_t end, const Acc& init,
                         F& body, ParallelChunkProofs<Acc>& proofs) {
    const std::uint64_t total =
        static_cast<std::uint64_t>(end) - static_cast<std::uint64_t>(begin);
    const std::size_t chunks = proofs.slots.size();
    parallelChunks(chunks, [&](std::size_t c) {
        const std::int64_t lo = parallelChunkBoundary(begin, total, c, chunks);
        const std::int64_t hi =
            parallelChunkBoundary(begin, total, c + 1, chunks);
        Acc acc = init;
        Acc low = init;
        Acc high = init;
        std::int64_t maxAbs = parallelExactAbsInt(init);
        for (std::int64_t i = lo; i < hi; ++i) {
            acc = body(acc, i);
            if (!parallelExactAccumulator(acc)) {
                proofs.exact.store(false, std::memory_order_relaxed);
                break;
            }
            if constexpr (Kind == ParallelCombineKind::Add) {
                if (acc < low) low = acc;
                if (acc > high) high = acc;
            } else if constexpr (Kind == ParallelCombineKind::Multiply) {
                const std::int64_t magnitude = parallelExactAbsInt(acc);
                if (magnitude > maxAbs) maxAbs = magnitude;
            }
        }
        proofs.slots[c].value = std::move(acc);
        if constexpr (Kind == ParallelCombineKind::Add) {
            proofs.low[c].value = low;
            proofs.high[c].value = high;
        } else if constexpr (Kind == ParallelCombineKind::Multiply) {
            proofs.magnitude[c].value = maxAbs;
        }
    });
}

// True when the sequential fold at chunk `c` is exact for every intermediate
// value in that chunk. Max/min are idempotent and need no magnitude proof.
template <ParallelCombineKind Kind, class Acc>
bool parallelPrefixFits(const Acc& acc, std::size_t chunk,
                        const ParallelChunkProofs<Acc>& proofs) {
    if constexpr (Kind == ParallelCombineKind::Add) {
        return parallelAddPrefixFits(acc, proofs.low[chunk].value,
                                     proofs.high[chunk].value);
    } else if constexpr (Kind == ParallelCombineKind::Multiply) {
        return parallelMultiplyPrefixFits(parallelExactAbsInt(acc),
                                          proofs.magnitude[chunk].value);
    } else {
        return true;
    }
}

}  // namespace detail

// The 5-argument form has no proven combine kind, so it fails closed to the
// exact sequential loop. Codegen always passes the kind template argument.
template <class Acc, class F, class Combine>
Acc parallelReduce(std::int64_t begin, std::int64_t end, Acc init, F body,
                   Combine combine) {
    (void)combine;
    return parallelReduce<Acc, F>(begin, end, std::move(init), std::move(body));
}

// ---------------------------------------------------------------------------
// parallel.reduce(range, init, body)  - exact native-integer fold.
//
// Codegen emits this form for `acc + rhs` over a native integer when rhs is
// proved pure: the closure yields the per-element addend only. Each chunk sums
// its addends from zero with the ordinary checked add, then the calling thread
// folds the chunk totals into `init` in index order. A chunk total is only
// used when the ordered prefix plus the chunk's local extrema stays inside the
// accumulator type - exactly the condition under which every intermediate of
// the sequential left-to-right loop also fits - so then the chunked total is
// the sequential total. Any local overflow, unprovable prefix, or exception
// discards the chunk work and reruns the exact sequential loop (including its
// overflow trap), so the observable result never changes.
// ---------------------------------------------------------------------------
template <class Acc, class F>
Acc parallelReduceIntegerAdd(std::int64_t begin, std::int64_t end, Acc init,
                             F body) {
    static_assert(std::is_integral_v<Acc>,
                  "the exact integer reduce folds an integer accumulator");
    auto sequential = [&]() -> Acc {
        Acc acc = init;
        for (std::int64_t i = begin; i < end; ++i) {
            acc = checked::add<Acc>(acc, body(i));
        }
        return acc;
    };
    if (end <= begin) return init;
    const std::uint64_t total =
        static_cast<std::uint64_t>(end) - static_cast<std::uint64_t>(begin);
    const std::size_t chunks = detail::parallelChunkCount(total);
    if (chunks <= 1) return sequential();

    std::vector<detail::PaddedSlot<Acc>> slots(chunks);
    std::vector<detail::PaddedSlot<Acc>> low(chunks);
    std::vector<detail::PaddedSlot<Acc>> high(chunks);
    std::atomic<bool> exact{true};
    detail::parallelChunks(chunks, [&](std::size_t c) {
        const std::int64_t lo =
            detail::parallelChunkBoundary(begin, total, c, chunks);
        const std::int64_t hi =
            detail::parallelChunkBoundary(begin, total, c + 1, chunks);
        Acc acc{};
        Acc chunkLow{};
        Acc chunkHigh{};
        try {
            for (std::int64_t i = lo; i < hi; ++i) {
                acc = checked::add<Acc>(acc, body(i));
                if (acc < chunkLow) chunkLow = acc;
                if (acc > chunkHigh) chunkHigh = acc;
            }
        } catch (...) {
            exact.store(false, std::memory_order_relaxed);
            return;
        }
        slots[c].value = acc;
        low[c].value = chunkLow;
        high[c].value = chunkHigh;
    });
    if (!exact.load(std::memory_order_relaxed)) return sequential();
    Acc acc = init;
    for (std::size_t c = 0; c < chunks; ++c) {
        if (!detail::parallelIntegerSumFits(acc, low[c].value) ||
            !detail::parallelIntegerSumFits(acc, high[c].value)) {
            return sequential();
        }
        acc = checked::add<Acc>(acc, slots[c].value);
    }
    return acc;
}

template <ParallelCombineKind Kind, class Acc, class F, class Combine>
Acc parallelReduce(std::int64_t begin, std::int64_t end, Acc init, F body,
                   Combine combine) {
    if constexpr (!std::is_same_v<std::remove_cv_t<Acc>, double>) {
        // The exactness guard is defined for cp3's double number type; any
        // other accumulator keeps the sequential semantics rather than risking
        // native integer overflow or a narrower float format.
        (void)combine;
        return parallelReduce<Acc, F>(begin, end, std::move(init),
                                      std::move(body));
    } else {
        if constexpr (Kind == ParallelCombineKind::Add) {
            if (init != 0) {
                return parallelReduce<Acc, F>(begin, end, std::move(init),
                                              std::move(body));
            }
        } else if constexpr (Kind == ParallelCombineKind::Multiply) {
            if (init != 1) {
                return parallelReduce<Acc, F>(begin, end, std::move(init),
                                              std::move(body));
            }
        }
        if (end <= begin) return init;
        if (!detail::parallelExactAccumulator(init)) {
            return parallelReduce<Acc, F>(begin, end, std::move(init),
                                          std::move(body));
        }
        const std::uint64_t total =
            static_cast<std::uint64_t>(end) - static_cast<std::uint64_t>(begin);
        const std::size_t chunks = detail::parallelChunkCount(total);
        if (chunks <= 1) {
            return parallelReduce<Acc, F>(begin, end, std::move(init),
                                          std::move(body));
        }
        detail::ParallelChunkProofs<Acc> proofs;
        proofs.slots.assign(chunks, detail::PaddedSlot<Acc>{init});
        if constexpr (Kind == ParallelCombineKind::Add) {
            proofs.low.assign(chunks, detail::PaddedSlot<Acc>{init});
            proofs.high.assign(chunks, detail::PaddedSlot<Acc>{init});
        } else if constexpr (Kind == ParallelCombineKind::Multiply) {
            proofs.magnitude.assign(
                chunks, detail::PaddedSlot<std::int64_t>{
                            detail::parallelExactAbsInt(init)});
        }
        detail::parallelChunkedPass<Kind>(begin, end, init, body, proofs);
        if (!proofs.exact.load(std::memory_order_relaxed)) {
            return parallelReduce<Acc, F>(begin, end, std::move(init),
                                          std::move(body));
        }
        Acc acc = init;
        for (std::size_t c = 0; c < chunks; ++c) {
            if (!detail::parallelPrefixFits<Kind>(acc, c, proofs)) {
                return parallelReduce<Acc, F>(begin, end, std::move(init),
                                              std::move(body));
            }
            acc = combine(std::move(acc), std::move(proofs.slots[c].value));
            if (!detail::parallelExactAccumulator(acc)) {
                return parallelReduce<Acc, F>(begin, end, std::move(init),
                                              std::move(body));
            }
        }
        return acc;
    }
}

// ---------------------------------------------------------------------------
// parallel.run(f1, f2, ...)  - results in argument order.
// ---------------------------------------------------------------------------
template <class... Fs>
auto parallelRun(Fs&&... fs) {
    using R = std::common_type_t<std::invoke_result_t<std::remove_cvref_t<Fs>>...>;
    constexpr std::size_t N = sizeof...(Fs);
    std::array<R, N> results{};
    auto tuple = std::forward_as_tuple(std::forward<Fs>(fs)...);
    detail::parallelInvokeAll<R>(results, tuple, std::make_index_sequence<N>{});
    return results;
}

}  // namespace cp3::runtime
