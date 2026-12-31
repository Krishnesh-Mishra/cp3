// =============================================================================
// cp3/src/parallel/parallel.cpp - the scheduler backing `parallel.*`.
//
// OWNERSHIP: runtime module. Part of the generated-code ABI.
//
// parallel.* schedules its numeric chunks through the vendored oneTBB
// (vendor/third_party/oneTBB, v2023.1.0, static libtbb.a) since the pool
// retirement. The public surface (cp3/parallel/parallel.hpp) is unchanged and
// TBB-free; this translation unit is the only one that references oneTBB, so
// the generated code sees the same headers as before.
//
// The worker/channel machinery (cp3/parallel/worker*.hpp) does NOT use this
// scheduler and is untouched: message passing keeps its FIFO order and its
// drops-on-terminate semantics on the event loop.
//
// The submitting loop owns promise settlement. A run task records its
// own error, so sibling tasks still finish. Range exceptions propagate to
// the synchronous caller or the async submission boundary.
//
// Nested regions keep the pool's serial-inline rule: inside oneTBB tasks,
// `inPoolWorker` is set for the task's duration (the pool held it set for the
// worker's whole lifetime; here it is scoped per task, which is strictly
// tighter and cannot leak onto a scheduler thread that later runs unrelated
// work). parallelChunkCount therefore collapses to one inline chunk for the
// nested call, exactly as it did on the pool. No explicit this_task_arena is
// required: the nested path never touches TBB, and oneTBB's own work stealing
// would handle arbitrary nesting without deadlock anyway.
// =============================================================================
#include "cp3/parallel/parallel.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <optional>

#include <tbb/blocked_range.h>
#include <tbb/info.h>
#include <tbb/task_arena.h>
#include <tbb/parallel_for.h>
#include <tbb/partitioner.h>

namespace cp3::runtime {
namespace {

// True while executing inside a `parallel.*` task. Scoped per task (a TBB
// worker thread serves many tasks, so the flag is set on entry and restored
// on exit, even when the task unwinds). Used to keep nested `parallel.*`
// inline, matching the pool's inPoolWorker flag.
thread_local bool inPoolWorker = false;

class InPoolWorkerScope {
public:
    InPoolWorkerScope() noexcept {
        previous_ = inPoolWorker;
        inPoolWorker = true;
    }
    ~InPoolWorkerScope() { inPoolWorker = previous_; }

    InPoolWorkerScope(const InPoolWorkerScope&) = delete;
    InPoolWorkerScope& operator=(const InPoolWorkerScope&) = delete;

private:
    bool previous_ = false;
};

// The scheduler's notion of available parallelism. `tbb::info::default_concurrency`
// is the size TBB would give a default arena; -1 on failure, which maps to 1
// (inline execution). Resolved once on first use and frozen, like the pool
// size was; -1 (or an environment where TBB cannot see its topology) means
// "run inline", never "fail".
std::size_t schedulerConcurrency() {
    static const std::size_t cached = [] {
        const int concurrency = tbb::info::default_concurrency();
        return concurrency <= 0 ? std::size_t{1} : static_cast<std::size_t>(concurrency);
    }();
    return cached;
}

}  // namespace

namespace detail {

std::size_t parallelChunkCount(std::uint64_t total) {
    if (total == 0) {
        return 1;
    }
    // A nested call is already on a scheduler task the outer region is
    // waiting for. Running one inline chunk keeps the nested work off the
    // scheduler and avoids the guarded chunk/combine work that cannot be
    // parallelized here.
    if (inPoolWorker) {
        return 1;
    }
    const std::size_t threads = schedulerConcurrency();
    const std::size_t limit = threads == 0 ? 1 : threads;
    // Eight chunks per worker: the machine's logical processors are not equal
    // (6 P-cores + 8 E-cores on the reference laptop), so a contiguous split
    // with one chunk per worker is paced by the slowest core. Oversubscribing
    // lets an idle scheduler thread take the next queued chunk; the ordered
    // combine keeps the result identical. Measured on compute-multi: 20 chunks
    // 42.5 ms, 40 -> 33.6, 80 -> 32.3, 160 -> 31.2, cpp 33.0. The running chunk
    // is the scheduling quantum, so on the 20-logical-CPU reference host the
    // default is now 160 chunks of ~6,250 elements (at 1M total) instead of
    // 80 of 12,500, shrinking the heavy-chunk tail a slow core can form.
    //
    // Grain guard: never split below 1,024 elements per chunk. The desired
    // 8x count applies only while total/chunks stays >= the grain; smaller
    // ranges get total/1024 chunks (floored, at least 1), so a tiny range
    // cannot explode into hundreds of near-empty chunks whose scheduling and
    // slot/combine overhead would dominate the work.
    //
    // Scope: this function is the single chunking decision shared by
    // parallel.for, the exact integer-add reduce, and the guarded double
    // reduce (all call parallelChunkCount), so the 8x default and the grain
    // apply consistently to all three. parallel.run does not use it (its
    // chunk count is the task arity / task-vector size) and is unchanged.
    constexpr std::size_t kChunksPerWorker = 8;
    constexpr std::uint64_t kMinimumChunkElements = 1024;
    const std::size_t desired =
        limit <= std::numeric_limits<std::size_t>::max() / kChunksPerWorker
            ? limit * kChunksPerWorker
            : limit;
    std::uint64_t chunks = total / kMinimumChunkElements;
    const std::uint64_t desiredChunks = static_cast<std::uint64_t>(desired);
    if (desiredChunks < chunks) {
        chunks = desiredChunks;
    }
    // chunks <= total/1024 <= total in the non-zero case, so no separate
    // per-element cap is needed; a sub-grain range collapses to one chunk.
    return chunks == 0 ? 1 : static_cast<std::size_t>(chunks);
}

std::int64_t parallelChunkBoundary(std::int64_t begin, std::uint64_t total,
                                   std::size_t chunk, std::size_t chunks) {
    if (chunks == 0) {
        return begin;
    }
    // Balanced split: q elements per chunk, and the first r chunks get one
    // extra. Every intermediate value is bounded by `total`, so the old
    // `total * chunk` product (which could overflow uint64/2^64) is gone.
    const std::uint64_t q = total / chunks;
    const std::uint64_t r = total % chunks;
    const std::uint64_t c = static_cast<std::uint64_t>(chunk);
    const std::uint64_t extra = c < r ? c : r;
    const std::uint64_t offset = q * c + extra;
    // The unsigned addition wraps modulo 2^64; the C++20 conversion back to
    // int64 is the same two's-complement value, so a range that starts
    // negative or crosses zero keeps exact boundaries.
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(begin) + offset);
}

void parallelChunksErased(std::size_t chunkCount,
                          const std::function<void(std::size_t)>& chunk) {
    if (chunkCount == 0) {
        return;
    }
    if (chunkCount == 1 || inPoolWorker || schedulerConcurrency() <= 1) {
        // Inline: the nested-region and single-worker path. Exceptions
        // propagate to the caller exactly as the previous pool's inline path
        // let them propagate on the calling thread.
        for (std::size_t c = 0; c < chunkCount; ++c) {
            chunk(c);
        }
        return;
    }
    const auto range = tbb::blocked_range<std::size_t>(0, chunkCount);
    const auto run = [&chunk](const tbb::blocked_range<std::size_t>& part) {
        const InPoolWorkerScope scope;
        for (std::size_t c = part.begin(); c != part.end(); ++c) chunk(c);
    };
    // Retain locality hints only for recurring, wide kernels on multi-node
    // hosts. Do not pin threads or infer an input's NUMA placement. On
    // heterogeneous cores let the default adaptive partitioner rebalance
    // the small chunks. Unavailable topology also leaves the default intact.
    if (chunkCount >= 16 && chunkCount >= schedulerConcurrency()) {
        static const bool locality = [] {
            const auto nodes = tbb::info::numa_nodes();
            if (nodes.size() < 2) return false;
            const auto types = tbb::info::core_types();
            return types.size() == 1 && types.front() >= 0;
        }();
        if (locality) {
            // The partitioner is mutable and must never serve overlapping
            // regions. Nested scheduler calls take the inline path above.
            static thread_local std::size_t previousCount = 0;
            static thread_local std::optional<tbb::affinity_partitioner> affinity;
            if (previousCount == chunkCount) {
                if (!affinity) affinity.emplace();
                tbb::parallel_for(range, run, *affinity);
                return;
            }
            previousCount = chunkCount;
            affinity.reset();
        }
    }
    tbb::parallel_for(range, run);
}

void enqueueParallel(std::function<void()> work) {
    // enqueue never joins the caller to the arena, even for singleton jobs.
    // The coordinator may subdivide a range. Only the chunks set inPoolWorker.
    static tbb::task_arena arena;
    arena.enqueue([work = std::move(work)] { work(); });
}

}  // namespace detail

}  // namespace cp3::runtime
