// =============================================================================
// src/runtime/tests/cycle_test.cpp - the automatic cycle collector driver.
//
// The tests pin the reclamation contract:
//
//   * an unreachable island is freed,
//   * a reachable island is not freed,
//   * a weak link reads `undefined` after the collection,
//   * a budgeted collection resumes where it stopped.
// =============================================================================
#include "harness.hpp"

#include "cp3/core/cycle.hpp"
#include "cp3/core/value.hpp"

namespace {

using cp3::runtime::CycleCollector;
using cp3::runtime::CycleObject;
using cp3::runtime::CycleRef;
using cp3::runtime::CycleWeakRef;

// The live-object counter the tests read.
int liveNodes = 0;

// A node with one strong edge: the shape the collector walks.
class TestNode : public CycleObject {
public:
    CycleWeakRef<TestNode> observer;
    CycleRef<TestNode> next;
    CycleRef<TestNode> branch;
    int value = 0;

    explicit TestNode(int v) : value(v) { ++liveNodes; }
    ~TestNode() override { --liveNodes; }

    void cp3_cycle_visit(CycleCollector& collector) override {
        collector.visitEdge(next);
        collector.visitEdge(branch);
    }
};

// Mirrors a generated class, including a private strong edge.
class CompactNode : public cp3::runtime::CycleInstance {
    CycleRef<CompactNode> next;
public:
    CompactNode() { ++liveNodes; }
    ~CompactNode() { --liveNodes; }
    void linkSelf() { next = cp3::runtime::cp3_cycle_self(*this); }
    void cp3_cycle_visit(CycleCollector& collector) { collector.visitEdge(next); }
};
static_assert(sizeof(CompactNode) == 2 * sizeof(void*));

struct DagNode : cp3::runtime::ConstructionDag {
    cp3::runtime::LocalRef<DagNode> left, right;
    DagNode(const cp3::runtime::LocalRef<DagNode>& a,
            const cp3::runtime::LocalRef<DagNode>& b) : left(a), right(b) {
        ++liveNodes;
    }
    ~DagNode() { --liveNodes; }
    void cp3_dag_release(auto& pending) noexcept {
        pending.visitEdge(left);
        pending.visitEdge(right);
    }
};

}  // namespace

int main() {
    // Duplicate child edges must enqueue a node only once. A shared leaf
    // with an external owner must survive the entire iterative drain.
    {
        using cp3::runtime::makeLocalRef;
        auto leaf = makeLocalRef<DagNode>(nullptr, nullptr);
        cp3::runtime::LocalRef<DagNode> head;
        for (int i = 0; i < 100000; ++i) {
            head = makeLocalRef<DagNode>(head, i % 2 ? head : leaf);
        }
        auto alias = head;
        head.reset();
        CP3_CHECK_EQ(liveNodes, 100001);
        alias.reset();
        CP3_CHECK_EQ(liveNodes, 1);
        CP3_CHECK_EQ(leaf.use_count(), 1U);
    }
    CP3_CHECK_EQ(liveNodes, 0);

    {
        auto node = CycleRef<CompactNode>::make(42);
        CP3_CHECK_EQ(cp3::runtime::classTypeId(node), 42U);
        CycleWeakRef<CompactNode> weak(node);
        CP3_CHECK_EQ(cp3::runtime::classTypeId(node.get()), 42U);
        node->linkSelf();
        CP3_CHECK_EQ(node.use_count(), 2U);
        node.reset();
        CP3_CHECK_EQ(CycleCollector::current().drain(), 1U);
        CP3_CHECK(weak.lock() == nullptr);
        CP3_CHECK_EQ(liveNodes, 0);
        auto replacement = CycleRef<CompactNode>::make(73);
        CP3_CHECK_EQ(cp3::runtime::classTypeId(replacement), 73U);
    }
    // Acyclic objects may become suspects after a temporary copy. When the
    // last strong owner leaves, the queue must release their control blocks.
    {
        CycleCollector& collector = CycleCollector::current();
        auto first = CycleRef<TestNode>::make(1, 1);
        auto middle = CycleRef<TestNode>::make(1, 2);
        auto last = CycleRef<TestNode>::make(1, 3);
        CycleWeakRef<TestNode> weak(middle);
        { auto temporary = first; }
        { auto temporary = middle; }
        { auto temporary = last; }
        CP3_CHECK_EQ(collector.suspectCount(), 3U);
        middle.reset();
        CP3_CHECK_EQ(collector.suspectCount(), 2U);
        CP3_CHECK(weak.lock() == nullptr);
        weak.reset();
        last.reset();
        CP3_CHECK_EQ(collector.suspectCount(), 1U);
        CP3_CHECK_EQ(collector.drain(), 0U);
        CP3_CHECK_EQ(first->value, 1);
        first.reset();
        CP3_CHECK_EQ(liveNodes, 0);
    }

    // --- an unreachable island is freed ---------------------------------------
    {
        CycleRef<TestNode> a = CycleRef<TestNode>::make(1, 1);
        CycleRef<TestNode> b = CycleRef<TestNode>::make(1, 2);
        a->next = b;
        b->next = a;
        CP3_CHECK_EQ(liveNodes, 2);
        // The island now only reaches itself: the counts never reach zero.
        a.reset();
        b.reset();
        CP3_CHECK_EQ(liveNodes, 2);
        CycleCollector::current().drain();
        CP3_CHECK_EQ(liveNodes, 0);
    }

    // --- a reachable island is not freed --------------------------------------
    {
        CycleRef<TestNode> a = CycleRef<TestNode>::make(1, 1);
        CycleRef<TestNode> b = CycleRef<TestNode>::make(1, 2);
        a->next = b;
        b->next = a;
        CycleRef<TestNode> keep = a;  // an outside reference
        a.reset();
        b.reset();
        CycleCollector::current().drain();
        // The island is alive: `keep` still holds it.
        CP3_CHECK_EQ(liveNodes, 2);
        keep.reset();
        CycleCollector::current().drain();
        CP3_CHECK_EQ(liveNodes, 0);
    }

    // --- a weak link reads undefined after the collection ---------------------
    {
        CycleWeakRef<TestNode> weak;
        {
            CycleRef<TestNode> a = CycleRef<TestNode>::make(1, 1);
            CycleRef<TestNode> b = CycleRef<TestNode>::make(1, 2);
            weak = CycleWeakRef<TestNode>(b);
            a->next = b;
            b->next = a;
            a.reset();
            b.reset();
            CycleCollector::current().drain();
            CP3_CHECK_EQ(liveNodes, 0);
            // The target is gone: the weak link reads undefined.
            CP3_CHECK(weak.lock() == nullptr);
        }
    }

    // --- a budgeted collection resumes ----------------------------------------
    {
        CycleCollector& collector = CycleCollector::current();
        collector.setBudget(2, 1000000);  // two nodes per pass
        {
            CycleRef<TestNode> nodes[8];
            for (int i = 0; i < 8; ++i) {
                nodes[i] = CycleRef<TestNode>::make(1, i);
            }
            for (int i = 0; i < 8; ++i) {
                nodes[i]->next = nodes[(i + 1) % 8];
            }
            for (int i = 0; i < 8; ++i) {
                nodes[i].reset();
            }
            CP3_CHECK_EQ(liveNodes, 8);
            // The budget cuts every pass short; the passes resume until the
            // island is reclaimed.
            CP3_CHECK_EQ(collector.collect(), 0U);
            {
                auto temporary = CycleRef<TestNode>::make(1, 9);
                { auto alias = temporary; }
                temporary.reset();
                CP3_CHECK_EQ(collector.suspectCount(), 1U);
            }
            std::size_t freed = 0;
            for (int pass = 0; pass < 32 && freed == 0; ++pass) {
                freed = collector.collect();
            }
            CP3_CHECK(freed > 0);
            CP3_CHECK_EQ(liveNodes, 0);
            collector.drain();
            CP3_CHECK_EQ(collector.suspectCount(), 0U);
        }
        collector.setBudget(CycleCollector::kMaxVisitedPerTick,
                            CycleCollector::kMaxMicrosPerTick);
    }

    // A rooted cycle and an unrelated, unreachable cycle can be buffered
    // for the same pass. The rooted one must not keep the unrelated one alive.
    {
        CycleCollector& collector = CycleCollector::current();
        auto reachable = CycleRef<TestNode>::make(1, 1);
        reachable->next = reachable;
        { auto alias = reachable; }
        auto garbage = CycleRef<TestNode>::make(1, 2);
        garbage->next = garbage;
        CycleWeakRef<TestNode> expired(garbage);
        garbage.reset();

        CP3_CHECK_EQ(collector.drain(), 1U);
        CP3_CHECK(expired.lock() == nullptr);
        CP3_CHECK_EQ(reachable->next->value, 1);

        // Clean up even if the regression manifests, so this test is usable
        // against the old collector too.
        if (auto leaked = expired.lock()) leaked->next.reset();
        reachable.reset();
        collector.drain();
        CP3_CHECK_EQ(liveNodes, 0);
    }

    // Reachability follows strong edges in their forward direction.
    {
        auto root = CycleRef<TestNode>::make(1, 1);
        root->next = root;
        auto child = CycleRef<TestNode>::make(1, 2);
        child->next = child;
        root->branch = child;
        CycleWeakRef<TestNode> observed(child);
        child.reset();
        auto upstream = CycleRef<TestNode>::make(1, 3);
        upstream->next = upstream;
        upstream->branch = root;
        CycleWeakRef<TestNode> expired(upstream);
        upstream.reset();

        auto& collector = CycleCollector::current();
        CP3_CHECK_EQ(collector.drain(), 1U);
        CP3_CHECK(expired.lock() == nullptr);
        CP3_CHECK(observed.lock() != nullptr);
        if (auto leaked = expired.lock()) leaked->next.reset();
        root.reset();
        CP3_CHECK_EQ(collector.drain(), 2U);
        CP3_CHECK(observed.lock() == nullptr);
    }

    // Destroying a member may drop the last strong and weak edges to a
    // different member before the collector has finished with its block.
    {
        auto first = CycleRef<TestNode>::make(1, 1);
        auto second = CycleRef<TestNode>::make(1, 2);
        first->next = second;
        first->observer = second;
        second->next = first;
        second.reset();
        first.reset();
        CP3_CHECK_EQ(CycleCollector::current().drain(), 2U);
        CP3_CHECK_EQ(liveNodes, 0);
    }

    // An edge to a rooted object outside the candidates is trial-counted.
    // The next trial must not count that same edge after it has died.
    {
        auto rooted = CycleRef<TestNode>::make(1, 1);
        rooted->next = rooted;
        CycleWeakRef<TestNode> observer(rooted);
        auto garbage = CycleRef<TestNode>::make(1, 2);
        garbage->next = garbage;
        garbage->branch = rooted;
        garbage.reset();

        auto& collector = CycleCollector::current();
        CP3_CHECK_EQ(collector.drain(), 1U);
        CP3_CHECK(observer.lock() != nullptr);
        rooted.reset();
        collector.drain();
        CP3_CHECK_EQ(liveNodes, 0);
    }

    // A move can take a counted edge out of the visited graph without
    // changing the reference counts. The old snapshot cannot reclaim it.
    {
        auto& collector = CycleCollector::current();
        collector.setBudget(1, 1000000);
        auto root = CycleRef<TestNode>::make(1, 1);
        auto child = CycleRef<TestNode>::make(1, 2);
        root->next = child;
        child->next = root;
        CycleWeakRef<TestNode> observer(child);
        child.reset();
        { auto alias = root; }
        CP3_CHECK_EQ(collector.collect(), 0U);
        auto taken = std::move(root->next);
        CP3_CHECK_EQ(collector.drain(), 0U);
        CP3_CHECK(observer.lock() != nullptr);
        taken.reset();
        root.reset();
        collector.drain();
        CP3_CHECK_EQ(liveNodes, 0);
        collector.setBudget(CycleCollector::kMaxVisitedPerTick,
                            CycleCollector::kMaxMicrosPerTick);
    }

    // Dropping a root while a trial is paused can destroy queued objects.
    // Their expired weak handles must stay safe until the trial is cleared.
    {
        auto& collector = CycleCollector::current();
        collector.setBudget(1, 1000000);
        auto head = CycleRef<TestNode>::make(1, 1);
        auto tail = CycleRef<TestNode>::make(1, 2);
        head->next = tail;
        CycleWeakRef<TestNode> observed(tail);
        tail.reset();
        { auto alias = head; }
        CP3_CHECK_EQ(collector.collect(), 0U);
        head.reset();
        CP3_CHECK(observed.lock() == nullptr);
        CP3_CHECK_EQ(collector.drain(), 0U);
        CP3_CHECK_EQ(liveNodes, 0);
        collector.setBudget(CycleCollector::kMaxVisitedPerTick,
                            CycleCollector::kMaxMicrosPerTick);
    }

    return cp3test::summary("cycle_test");
}
