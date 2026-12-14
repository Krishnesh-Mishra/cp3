// =============================================================================
// src/runtime/src/core/cycle.cpp - the trial-deletion cycle collector.
//
// The collector runs at the loop safe points (between macrotasks, where the
// microtask queue already drained). It only ever visits the suspects: the
// objects whose count dropped without reaching zero. A pass is bounded by a
// visited-node budget and a time budget, and it is resumable: a pass that
// runs out of budget continues where it stopped on the next call.
//
// Trial deletion counts internal edges into candidates. External references
// preserve their targets and the candidates reachable from those targets.
// Unrelated garbage in the same batch is still reclaimed.
//
// There is no whole-heap scan, no stop-the-world pause and no background
// thread: the collector is per-loop (thread-local) and single-threaded.
// =============================================================================
#include "cp3/core/cycle.hpp"

#include <chrono>

namespace cp3::runtime {

// The thread-local activation/current state lives in cycle.hpp
// (`detail::activeCollector`, `detail::activeWatch`,
// `detail::currentCollector`) so the header's inline release path and
// `collectAtSafePoint` can reach it without an extern call.

CycleCollector::~CycleCollector() {
    if (detail::activeCollector == this) detail::activeCollector = nullptr;
    if (detail::currentCollector == this) detail::currentCollector = nullptr;
}

CycleCollector& CycleCollector::current() {
    thread_local CycleCollector collector;
    if (!detail::currentCollector) detail::currentCollector = &collector;
    return collector;
}

// `collectAtSafePoint()` is defined inline in cycle.hpp (with its
// no-pending-work early-out); there is no out-of-line copy here.

CycleCollector::Watch::Watch() noexcept
    : collector_(detail::activeCollector), previous_(detail::activeWatch) {
    detail::activeWatch = &collector_;
}

CycleCollector::Watch::~Watch() {
    if (previous_) *previous_ = collector_;
    detail::activeWatch = previous_;
}

void CycleCollector::invalidateTrial() noexcept {
    if (trialActive_) visitMode_ = VisitMode::Abort;
}

void CycleCollector::suspect(CycleControl* control) {
    if (control->buffered) return;
    if (!suspects_ && !trialActive_) {
        detail::activeCollector = this;
        if (detail::activeWatch) *detail::activeWatch = this;
    }
    control->buffered = true;
    control->next = suspects_;
    control->previousLink = &suspects_;
    if (suspects_) suspects_->previousLink = &control->next;
    suspects_ = control;
    ++suspectCount_;
}

void CycleCollector::forgetExpired(CycleControl* control) noexcept {
    // A paused trial may still use a queued control block. Keep the
    // existing queue ownership until that trial finishes.
    if (trialActive_) return;
    *control->previousLink = control->next;
    if (control->next) control->next->previousLink = control->previousLink;
    control->next = nullptr;
    control->previousLink = nullptr;
    control->buffered = false;
    --suspectCount_;
}

void CycleCollector::markGray(CycleControl* control) { gray_.push_back(control); }

void CycleCollector::restore() {
    // The graph changed. Release the old snapshot and give the candidates a
    // fresh trial after the current callback, including any newly dead cycles.
    for (CycleControl* x : touched_) x->trial = 0;
    for (CycleControl* x : gray_) {
        if (!x->expired) x->color = CycleColor::Purple;
        suspect(x);
    }
    touched_.clear();
    gray_.clear();
    grayIndex_ = 0;
    visitMode_ = VisitMode::Trial;
}

void CycleCollector::markLive(CycleControl* control) {
    // During the live scan, trial stores the candidate's current slot. Grow
    // the live prefix in place, using it as the traversal queue.
    auto& slot = gray_[control->trial];
    auto& firstGarbage = gray_[grayIndex_++];
    firstGarbage->trial = control->trial;
    std::swap(slot, firstGarbage);
    control->color = CycleColor::Live;
}

void CycleCollector::preserveLive() {
    for (CycleControl* x : touched_) {
        if (x->color != CycleColor::Gray) x->trial = 0;
    }
    grayIndex_ = 0;
    for (std::size_t i = 0; i < gray_.size(); ++i) {
        CycleControl* x = gray_[i];
        const bool external = x->trial < x->owners;
        x->trial = i;
        if (external) markLive(x);
    }
    visitMode_ = VisitMode::Preserve;
    for (std::size_t i = 0; i < grayIndex_; ++i) {
        gray_[i]->visitChildren(*this);
    }
    visitMode_ = VisitMode::Trial;

    for (CycleControl* x : gray_) {
        if (x->color == CycleColor::Live) x->color = CycleColor::White;
        x->trial = 0;
    }
    gray_.erase(gray_.begin(), gray_.begin() + static_cast<std::ptrdiff_t>(grayIndex_));
}

std::size_t CycleCollector::collectGarbage() {
    // The island is garbage: the collector owns it. Two phases. First every
    // object is destroyed; each member's edges are released as the object's
    // storage goes, and a Black control's release is a no-op (its block is
    // owned by the collector). Only once every value is destroyed may the
    // blocks be released: deleting a member's block mid-destruction would
    // leave the other members reading a freed control.
    // Each garbage candidate had an incoming counted edge. Any extra
    // entries in the touched list may survive and need their trial reset
    // before a destructor queues them for a later pass.
    if (touched_.size() > gray_.size()) {
        for (CycleControl* x : touched_) x->trial = 0;
    }
    for (CycleControl* x : gray_) {
        x->color = CycleColor::Black;
    }
    std::size_t freed = 0;
    for (CycleControl* x : gray_) {
        x->destroyValue();
        ++freed;
        ++freed_;
    }
    for (CycleControl* x : gray_) {
        if (x->weak == 0) {
            x->destroyAndRelease();
        } else {
            // A weak observer still holds the block: the block survives until
            // the observer is gone, and its reads answer `undefined`.
            x->expired = true;
        }
    }
    touched_.clear();
    gray_.clear();
    grayIndex_ = 0;
    return freed;
}

std::size_t CycleCollector::collect() {
    return collectBatch<true>();
}

template <bool Budgeted>
std::size_t CycleCollector::collectBatch() {
    if (!hasPendingWork()) return 0;
    std::chrono::steady_clock::time_point deadline;
    if constexpr (Budgeted) {
        deadline = std::chrono::steady_clock::now() + std::chrono::microseconds(maxMicros_);
    }
    // The budget is per tick, not per trial: a resumed trial gets a fresh
    // budget.
    visited_ = 0;
    if (!trialActive_) {
        // Take the suspects buffer as the roots of the trial.
        gray_.clear();
        touched_.clear();
        grayIndex_ = 0;
        visitMode_ = VisitMode::Trial;
        CycleControl* s = suspects_;
        suspects_ = nullptr;
        suspectCount_ = 0;
        while (s != nullptr) {
            CycleControl* next = s->next;
            s->next = nullptr;
            s->previousLink = nullptr;
            s->buffered = false;
            if (s->expired) {
                // Plain reference counting already destroyed the object; the
                // block only needs releasing now.
                if (s->weak == 0) s->destroyAndRelease();
                s = next;
                continue;
            }
            if (s->color == CycleColor::White ||
                s->color == CycleColor::Purple) {
                s->color = CycleColor::Gray;
                gray_.push_back(s);
            }
            s = next;
        }
        trialActive_ = true;
    }
    // MarkGray: walk the island, within the budget.
    while (visitMode_ != VisitMode::Abort && grayIndex_ < gray_.size()) {
        if constexpr (Budgeted) {
            if (visited_ >= maxVisited_) break;
            if (visited_ > 0 && std::chrono::steady_clock::now() >= deadline) break;
            ++visited_;
        }
        CycleControl* x = gray_[grayIndex_++];
        x->visitChildren(*this);
    }
    if (visitMode_ == VisitMode::Abort) {
        // Drop the invalid snapshot before returning to the loop.
        restore();
        trialActive_ = false;
        return 0;
    }
    if (grayIndex_ < gray_.size()) {
        // The budget ran out: the next pass resumes the trial where this one
        // stopped.
        return 0;
    }
    // An externally owned object preserves the objects it can reach, even
    // when unrelated, fully internal cycles were buffered in the same pass.
    for (CycleControl* x : gray_) {
        if (x->trial < x->owners) {
            preserveLive();
            break;
        }
    }
    const std::size_t freed = collectGarbage();
    trialActive_ = false;
    return freed;
}

std::size_t CycleCollector::drain() {
    std::size_t freed = 0;
    while (hasPendingWork()) freed += collectBatch<false>();
    return freed;
}

}  // namespace cp3::runtime
