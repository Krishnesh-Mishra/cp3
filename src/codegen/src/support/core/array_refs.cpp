// cp3-lint: allow-file-size - the proof and its walkers share file-local facts.
// =============================================================================
// src/codegen/src/support/array_refs.cpp - array reads bound by reference.
//
// `const word = words[i]` used to lower to `arrayAt<E>`, which returns a fresh
// `std::string` per lookup. The element is only read, so the copy can be
// dropped by binding a const reference, provided the element cannot be
// invalidated while the reference is alive.
//
// The proof is whole-unit and complete-or-nothing: a construct this walk does
// not model rejects every candidate. A candidate is accepted only when:
//
//   * the array binding is declared once with an array-literal initializer (so
//     an incoming alias cannot be mutated through another name);
//   * the array is never mutated, never assigned, never exported and never
//     handed to unknown code anywhere in the unit (a mutator call, an element
//     or `length` write, a plain value read, a call argument, a return, an
//     object/fresh-array literal, an arrow capture, a `for...of` source);
//   * the array outlives the reference: it is a namespace-scope global, or it
//     is declared in the same frame as the candidate (an array in an outer
//     frame could die while the candidate's frame lives on);
//   * the result binding is a `const` declared once, never written
//     (including writes rooted at it, such as `word.length = 0`) and read only
//     in the frame that declares it (a read in a deeper frame is a capture,
//     and a capture can outlive the array). A declared type on the binding is
//     admitted only when it is exactly the element type. Separately gated in
//     `analyzeArrayRefs` below; also mirrored in the emission guard in
//     emit/decl/decl.cpp, which re-checks the C++ spelling.
//
// Element types are the scalar-like shapes (number, string, boolean, enum)
// plus two handle shapes: a counted class handle (`Ref<T>` / `LocalRef<T>` /
// `CycleRef<T>`, Shape::ClassRef) and a nested array (`Array<E>`,
// Shape::Array). Handles are admitted only under the same proof above: the
// hazard is slot aliasing (a later `arr[i] = other` would change what the
// reference reads where a snapshot copy would not), and the
// never-mutated/never-escaped proof is what rules that write out. Under it,
// every read of the binding observes the slot value the copying binding
// captured, and a use that stores the handle elsewhere copies it out of the
// slot at that point, exactly as the copying binding would. Object shapes,
// unions/optionals and raw-pointer native handles stay on the copying form.
// A unit that declares a class still bails out whole-unit (see `scanStmt`),
// so a class-handle element qualifies in practice only when its class is
// declared in another unit (and its model is already registered).
//
// A second, region-scoped admission covers nested-array and counted
// class handles in loop bodies (`const queue = queues[target]` followed
// by `queue.push(v)`; `const bi = bodies[i]` followed by field reads
// and pure `Math.*` calls): the whole-unit proof rejects those twice
// (the container is mutated during its fill phase; the binding is
// root-written by the push). For handle elements neither matters —
// pushing through the binding, or a field write through a class
// handle, mutates the shared pointee/storage identically under a copy
// or a reference. What must hold instead is region-local, checked by
// RegionBorrowScan below: from the declarator to the end of its
// enclosing block nothing writes the container or the slot, the only
// calls are allowlisted non-callback methods on the binding itself or
// on another binding proven fresh (array-literal declarator, never
// plain-written in the unit — its storage cannot alias the container,
// so mutating it cannot move the borrowed slot; any other call could
// reach the container through a module-scope alias) plus unbound
// `Math.*` member calls (the exact whitelist test of the snapshot
// scan's `callAllowed` in emit/control/control.cpp: the receiver is
// the `Math` namespace identifier with no resolved user binding and
// no value binding for the name — pure calls that can neither reseat
// the slot nor mutate the container; their arguments are still walked
// and judged like any other region expression), and nothing awaits
// (another task could write the slot meanwhile).
// Scalars stay whole-unit-only here; they additionally qualify under
// the loop-region admission below.
//
// A third admission extends the same region proof from index reads to
// field reads: `const child = node.left` (rooted at a tracked binding)
// binds by const reference to the field storage instead of copying the
// handle out of it. The copy it drops is only worth dropping for the
// counted-handle shapes (a `Ref`/`LocalRef`/`CycleRef` field, bare or
// behind `OptionalHandle<...>`, and a nested `Array<E>` field, bare or
// likewise wrapped): those copies retain/release on every declarator in
// a loop body. Scalars keep the whole-unit proof above (index reads
// only). The root binding must own its pointee outright (not an
// admitted reference declarator, not a non-owning/identity-borrowed
// parameter, not a cell): a non-owning root aliases a pointee some
// other binding may solely own. The guarded write targets in the
// region are the root binding (any plain write reseats the pointee
// the reference points into), the (root, field) path itself at any
// depth, and the candidate binding (plain writes anywhere, via
// BindingUseScan). Writes rooted at the root to other fields and
// depth-1 writes rooted at the candidate to other fields are
// admitted: both mutate the same pointee identically under a copy or
// a reference. Plain writes to third bindings are admitted only to
// same-frame let/const copy-outs declared after the candidate.
// StructuralWalk does not descend into `as`/`!` operands, so any
// such wrapper — in the region (FieldRegionBorrowScan) or anywhere
// in the unit (BindingUseScan) — rejects, as does every member
// access resolving to a class accessor (getters/setters run user
// code) and every allowlisted candidate method whose binding is not
// a builtin `Array<...>`. Everything else (any other call, await,
// `new`, a closure or class creation, a write rooted at a third
// binding that could alias the root pointee) rejects. The spelling
// mirrors the ordinary field-read emission exactly (see the field
// branch of `arrayRefDeclText` in emit/decl/decl.cpp, which re-checks
// the C++ form against the class model and fails closed). Declarators
// admitted here share `arrayRefDecls_` with the index lanes; the
// `intOn()` gate in `declaratorText` covers both. Unlike the array
// lanes, this admission is region-local and identity-keyed, so it runs
// even when the name-based whole-unit walk is incomplete (a unit that
// declares classes — the tree shapes — is exactly that case; blocks
// inside class bodies are never collected by that walk, so candidates
// there simply stay on the copying emission).
//
// A fourth admission covers plain identifier aliases: `const n = node;`
// binds by const reference to the source binding's storage instead of
// copying the handle out of it (the tree-walk `const n = node` shape: a
// retain/release pair on every visit). The copy and the reference differ
// only if the source SLOT is reseated while the alias is live — pointee
// (or shared array-storage) mutation observes identically either way, a
// handle copy alias included — so the proof guards the slot, keyed by
// binding identity in BindingUseScan (extended with declaration frames
// and ref-parameter marks) plus IdentRegionBorrowScan over the region
// from the declarator to the end of its enclosing block:
//   * the candidate is a `const` single plain-identifier declarator
//     whose initializer is a plain identifier resolving to a different
//     binding; it is never plain-written and read only in its declaring
//     frame (the field-lane BindingUseScan checks), and no parameter
//     default anywhere mentions it (defaults evaluate at call time in
//     the enclosing scope, so a mention there is a capture);
//   * the source binding is never plain-written anywhere in the unit
//     (unit-wide, stronger than the region: a write before the
//     declarator or after the block is also rejected), is not a `ref`
//     parameter (its slot is the caller's storage, aliased through a
//     binding this scan cannot see), and is never mentioned in a
//     parameter default unless it is a const global;
//   * the source slot outlives the alias: it is a namespace-scope
//     `const` global that is not exported (a `let` global could be
//     reseated cross-unit or through a `ref` argument handed over by a
//     closure invoked in the region, neither visible here; a const
//     slot can be neither written nor passed to a mutable `ref`), or it
//     is declared in the candidate's own frame — a readable same-frame
//     declaration's scope encloses the declarator, so its storage
//     outlives the candidate's block — and a non-global source is read
//     only in that frame, so no closure can capture the slot;
//   * inside the region (declarator to the end of the enclosing block)
//     nothing plain-writes the source or candidate binding (rooted
//     writes through either — field/element stores into the shared
//     pointee/storage — are admitted: identical under a copy), the
//     source is never passed as a direct call/`new` argument (a `ref`
//     callee could reseat the slot through it; by-value callee slots
//     are the callee's own copies and cannot), and no closure, class,
//     `await` or `for await` appears (a suspension or a fresh frame
//     could reseat the slot or capture it while the alias is live).
//     Ordinary calls in the region are admitted: with the slot stable
//     and the source never captured, escaped by reference, or suspended
//     over, a callee can only mutate the shared pointee, which the
//     copying alias observes exactly as the reference does; the slot
//     itself retains the pointee for the alias's whole region, so no
//     pointee-stability proof beyond slot stability is needed. The
//     binding shape mirrors the field lane (`fieldRefShapeOk`): counted
//     handles and nested arrays, bare or behind `OptionalHandle<...>`,
//     scalars excluded. Chains compose: when the source is itself an
//     admitted borrow (field/index/identifier lane), that lane's proof
//     already forbids reseating the ultimate slot in this region; when
//     it is not admitted it spells as an ordinary copy slot, which this
//     proof's own never-written check covers. Blocks inside class
//     bodies and the module top level are not collected, as in the
//     other lanes. The emission guard in decl.cpp re-checks the slot's
//     storage type against the binding type and fails closed to the
//     copying spelling on any mismatch (a cell source, a narrowed
//     optional source, a wider annotation, an imported source).
//
// A fourth admission extends the region proof to scalar index reads in
// loop bodies (`const word = words[idx]` in a counting loop whose
// container was push-filled before the loop): the whole-unit proof
// rejects those because the container is mutated unit-wide during the
// fill, yet no mutation can reach the slot while the reference lives
// if the whole innermost loop body containing the declarator is clean.
// Container facts stay whole-unit and name-based (declared once, a
// fresh array-literal initializer, never plain-written and never
// escaped anywhere in the unit; mutator pushes -- the fill -- are
// explicitly allowed). The loop-body scan (ScalarLoopBorrowScan below,
// keyed by binding identity) walks the entire loop body block -- from
// its first statement, through the declarator, to its end, which also
// covers the after-declarator region -- and rejects any container- or
// candidate-rooted write, any member/index-rooted write at all (a
// third binding's field store could run a setter), any container read
// other than as an index object or a known non-mutating member
// (`length`, `at`, `includes`, ...), and any `await`, `new`, closure
// or class creation. Plain writes to other bindings are admitted.
// Calls are fail-closed with three narrow allowances, each only for
// non-optional member calls on a plain-identifier receiver with no
// callback argument (a function argument is itself rejected by the
// walk): known non-callback readers on the container itself;
// non-mutator, non-callback methods on the scalar candidate (builtin
// methods on an immutable scalar value); and, on OTHER receivers, only
// (i) `get`/`has`/`set`/`delete`/`clear`/... on a binding declared by a
// declarator in this unit whose type is the std `Map`/`Set` family, or
// (ii) non-callback array methods on a distinct binding in the
// proven-fresh set RegionBorrowScan uses (a fresh array-literal
// declarator, never plain-written in the unit). Every other call -- plain functions, imported
// singletons, user-class methods, candidate mutators -- rejects: such a
// callee could reach the container through an alias this scan cannot
// see. Allowance (i)/(ii) additionally carries a reliance condition
// (checked in `scalarLoopFactsSafe`): if the scan relied on an
// other-receiver call, every read of the container binding in the unit
// (BindingUseScan) must sit in the container's declaring frame and the
// container must not be mentioned in any parameter default, so no
// nested frame captured the container and no stored closure over it
// can be invoked by the receiver while the reference is live; absent
// that, the only paths to the container are a bare value read, which
// the never-escaped fact already excludes unit-wide. The candidate
// keeps the region conditions (const single declarator, never
// plain-written, read only in its declaring frame, declared type
// exactly the element type) and the element must be a scalar shape
// (`Number`/`String`/`Bool`/`Enum`) mirroring the emission guard
// `admissibleArrayRefElement` in emit/decl/decl.cpp, which re-checks
// the spelling. Handles stay on the lanes above.
//
// The emitted read uses `arrayAtRef` (same bounds check and panic as
// `arrayAt`), documented in cp3/array_extras.hpp.
// =============================================================================
#include "detail/generator/generator.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "detail/class/structural_walk.h"
#include "detail/generator/family.h"
#include "cp3/host/native_types.hpp"

namespace cp3 {

using namespace detail;

namespace {

// The array members that read (or mutate) the receiver without storing it.
bool isKnownArrayMember(const std::string& name, bool& mutates) {
    static const std::unordered_set<std::string> kMutating = {
        "push", "pop", "shift", "unshift", "splice", "sort", "parallelSort", "reverse",
        "fill", "copyWithin", "unique", "shuffle"};
    static const std::unordered_set<std::string> kReading = {
        "length", "forEach", "map", "filter", "reduce", "reduceRight", "find",
        "findIndex", "some", "every", "includes", "indexOf", "lastIndexOf",
        "join", "slice", "concat", "flat", "flatMap", "keys", "values",
        "entries", "toString", "at", "binarySearch", "toSorted",
        "toReversed"};
    mutates = kMutating.count(name) != 0;
    return mutates || kReading.count(name) != 0;
}

// A freshly allocated array: `[...]`.
//
// Only an array literal counts. The `Array(...)` / `new Array(...)` forms are
// excluded on purpose: `Array` is an ordinary global name, so a unit that
// declares its own `Array` (or receives one through an import) can hand back
// storage that another name in the unit also owns. A literal cannot.
bool freshArrayInit(const Expr* e) {
    return e != nullptr && e->kind == NodeKind::ArrayLiteral;
}

bool isScalarElement(Shape shape) {
    return shape == Shape::Number || shape == Shape::String ||
           shape == Shape::Bool || shape == Shape::Enum;
}

// The handle element shapes admitted beside the scalars: a nested array
// (`::cp3::runtime::Array<E>`) and a counted class handle. The spelling
// prefix is checked because Shape::ClassRef also covers native raw-pointer
// handles (`T*`), whose pointee lifetime the slot does not own; only the
// counted-handle spellings `classify` emits for user and native-record
// classes qualify (`Ref`, `LocalRef`, and the cycle-collector `CycleRef`,
// whose const accessors are shallow like the other two).
bool isHandleElement(const CppInfo& ec) {
    if (ec.shape == Shape::Array) return true;
    if (ec.shape != Shape::ClassRef) return false;
    return ec.cpp.rfind("::cp3::runtime::Ref<", 0) == 0 ||
           ec.cpp.rfind("::cp3::runtime::LocalRef<", 0) == 0 ||
           ec.cpp.rfind("::cp3::runtime::CycleRef<", 0) == 0;
}

// The binding shapes a field-read declarator may bind by reference: the
// counted handles and nested arrays of `isHandleElement`, bare or behind
// the nullable-handle spelling (`OptionalHandle<H>` — the `Node | null`
// field shape of the tree benchmarks, whose copy retains/releases the
// inner handle). `Maybe<H>` spells primitives only, so the prefix check
// excludes it in practice. Mirrors the emission-side gate in
// emit/decl/decl.cpp (`admissibleFieldRefElement`).
bool fieldRefShapeOk(const CppInfo& ci) {
    if (!ci.representable) return false;
    if (isHandleElement(ci)) return true;
    if (ci.shape != Shape::Optional && ci.shape != Shape::Maybe) {
        return false;
    }
    static const std::string kPrefix = "::cp3::runtime::OptionalHandle<";
    if (ci.cpp.rfind(kPrefix, 0) != 0 || ci.cpp.empty() ||
        ci.cpp.back() != '>') {
        return false;
    }
    const std::string inner =
        ci.cpp.substr(kPrefix.size(), ci.cpp.size() - kPrefix.size() - 1);
    return inner.rfind("::cp3::runtime::Array<", 0) == 0 ||
           inner.rfind("::cp3::runtime::Ref<", 0) == 0 ||
           inner.rfind("::cp3::runtime::LocalRef<", 0) == 0 ||
           inner.rfind("::cp3::runtime::CycleRef<", 0) == 0;
}

// The frames a name is read in. The walk records the shallowest and the
// deepest frame; a name read only in its own frame is never captured.
struct FrameRange {
    int min = -1;
    int max = -1;
    void add(int depth) {
        if (min < 0 || depth < min) min = depth;
        if (depth > max) max = depth;
    }
};

struct Facts {
    std::unordered_map<std::string, int> decls;
    std::unordered_map<std::string, const VariableDeclarator*> declSites;
    std::unordered_set<std::string> written;
    // Writes whose target is a member/index rooted at the name (`word[0] =`,
    // `word.length =`, `arr[0]++`).
    std::unordered_set<std::string> rootWritten;
    // The frames each name is read in (a read in a deeper frame than the
    // declaration is a capture).
    std::unordered_map<std::string, FrameRange> reads;
    // The frame each name is declared in.
    std::unordered_map<std::string, int> declFrame;
    // Names declared directly in the module body: a namespace-scope global,
    // which outlives every frame in the unit.
    std::unordered_set<std::string> globals;
    // Names mutated anywhere (a mutator call or any write).
    std::unordered_set<std::string> mutated;
    // Names read in a value position that could hand out or retain the value.
    std::unordered_set<std::string> escaped;
    // Names declared with a freshly allocated array initializer.
    std::unordered_set<std::string> freshArray;
    // The same fresh-literal declarators keyed by binding identity
    // (declarator node id, the key `resolvedBindings` maps uses to):
    // unlike the name-keyed set above, this distinguishes same-named
    // bindings in sibling scopes.
    std::unordered_map<std::uint32_t, const VariableDeclarator*> freshArrayBindings;
    // The frame depth of the walk: 0 is the module frame, 1 a function or
    // arrow body, deeper for a nested one.
    int depth = 0;
    // The block depth of the walk: 0 at the module body level, deeper inside
    // a block. A module-body binding that is not inside a block is a global.
    int blockDepth = 0;
    // Every block of the unit, with the frame it sits in.
    std::vector<const BlockStatement*> blocks;
    std::vector<int> blockFrames;
    // Parallel to `blocks`: the innermost enclosing loop body block of
    // each block (the block itself for a loop body), or nullptr when no
    // loop in the same frame encloses it. The stack is cleared on frame
    // entry, so a block inside a closure defined in a loop never claims
    // that loop.
    std::vector<const BlockStatement*> blockLoopBody;
    std::vector<const BlockStatement*> loopBodyStack;
    bool complete = true;
};

void scanStmt(const Stmt& st, Facts& f);
void scanExpr(const Expr& e, Facts& f);

// A read of `name` in the current frame.
void noteRead(const std::string& name, Facts& f) {
    f.reads[name].add(f.depth);
}

void markWritten(const std::string& name, Facts& f) {
    f.written.insert(name);
    f.mutated.insert(name);
}

void markRootWritten(const std::string& name, Facts& f) {
    f.rootWritten.insert(name);
    f.mutated.insert(name);
}

const Identifier* rootIdentifier(const Expr& e) {
    if (e.kind == NodeKind::Identifier) {
        return &static_cast<const Identifier&>(e);
    }
    if (e.kind == NodeKind::MemberExpr) {
        const auto& m = static_cast<const MemberExpr&>(e);
        return m.object ? rootIdentifier(*m.object) : nullptr;
    }
    if (e.kind == NodeKind::IndexExpr) {
        const auto& ix = static_cast<const IndexExpr&>(e);
        return ix.object ? rootIdentifier(*ix.object) : nullptr;
    }
    return nullptr;
}

// Visit the index expressions inside a member/index write target; the object
// chain itself is handled by `rootIdentifier`.
void scanTargetParts(const Expr& e, Facts& f) {
    if (e.kind == NodeKind::IndexExpr) {
        const auto& ix = static_cast<const IndexExpr&>(e);
        if (ix.index) scanExpr(*ix.index, f);
        if (ix.object) scanTargetParts(*ix.object, f);
        return;
    }
    if (e.kind == NodeKind::MemberExpr) {
        const auto& m = static_cast<const MemberExpr&>(e);
        if (m.object) scanTargetParts(*m.object, f);
    }
}

// A write target: `x =`, `x++`, `delete x`, `x.m =`, `x[i] =`, `x[i]++`.
void writeTarget(const Expr& e, Facts& f) {
    if (e.kind == NodeKind::Identifier) {
        markWritten(static_cast<const Identifier&>(e).name, f);
        return;
    }
    if (e.kind == NodeKind::MemberExpr || e.kind == NodeKind::IndexExpr) {
        if (const Identifier* root = rootIdentifier(e)) {
            markRootWritten(root->name, f);
        } else if (e.kind == NodeKind::MemberExpr) {
            const auto& m = static_cast<const MemberExpr&>(e);
            if (m.object) scanExpr(*m.object, f);
        } else {
            const auto& ix = static_cast<const IndexExpr&>(e);
            if (ix.object) scanExpr(*ix.object, f);
        }
        scanTargetParts(e, f);
        return;
    }
    // A destructuring assignment target is not modelled by this walk.
    f.complete = false;
}

// A binding-pattern declaration: names introduced plus default expressions.
void scanPatternDecl(const Node& n, Facts& f) {
    switch (n.kind) {
        case NodeKind::Identifier: {
            const std::string& name = static_cast<const Identifier&>(n).name;
            ++f.decls[name];
            if (f.declFrame.find(name) == f.declFrame.end()) {
                f.declFrame[name] = f.depth;
            }
            if (f.depth == 0 && f.blockDepth == 0) f.globals.insert(name);
            return;
        }
        case NodeKind::AssignmentPattern: {
            const auto& ap = static_cast<const AssignmentPattern&>(n);
            if (ap.left) scanPatternDecl(*ap.left, f);
            if (ap.right) scanExpr(*ap.right, f);
            return;
        }
        case NodeKind::RestElement: {
            const auto& re = static_cast<const RestElement&>(n);
            if (re.argument) scanPatternDecl(*re.argument, f);
            return;
        }
        case NodeKind::ArrayPattern: {
            const auto& ap = static_cast<const ArrayPattern&>(n);
            for (const auto& el : ap.elements) {
                if (el) scanPatternDecl(*el, f);
            }
            if (ap.rest) scanPatternDecl(*ap.rest, f);
            return;
        }
        case NodeKind::ObjectPattern: {
            const auto& op = static_cast<const ObjectPattern&>(n);
            for (const auto& prop : op.properties) {
                if (!prop) continue;
                if (prop->computed && prop->key) scanExpr(*prop->key, f);
                if (prop->value) scanPatternDecl(*prop->value, f);
            }
            if (op.rest) scanPatternDecl(*op.rest, f);
            return;
        }
        default:
            f.complete = false;
            return;
    }
}

// A binding-pattern write (assignment or `for (... of ...)` target).
void scanPatternWrite(const Node& n, Facts& f) {
    switch (n.kind) {
        case NodeKind::Identifier:
            markWritten(static_cast<const Identifier&>(n).name, f);
            return;
        case NodeKind::AssignmentPattern: {
            const auto& ap = static_cast<const AssignmentPattern&>(n);
            if (ap.left) scanPatternWrite(*ap.left, f);
            if (ap.right) scanExpr(*ap.right, f);
            return;
        }
        case NodeKind::RestElement: {
            const auto& re = static_cast<const RestElement&>(n);
            if (re.argument) scanPatternWrite(*re.argument, f);
            return;
        }
        case NodeKind::ArrayPattern: {
            const auto& ap = static_cast<const ArrayPattern&>(n);
            for (const auto& el : ap.elements) {
                if (el) scanPatternWrite(*el, f);
            }
            if (ap.rest) scanPatternWrite(*ap.rest, f);
            return;
        }
        case NodeKind::ObjectPattern: {
            const auto& op = static_cast<const ObjectPattern&>(n);
            for (const auto& prop : op.properties) {
                if (!prop) continue;
                if (prop->computed && prop->key) scanExpr(*prop->key, f);
                if (prop->value) scanPatternWrite(*prop->value, f);
            }
            if (op.rest) scanPatternWrite(*op.rest, f);
            return;
        }
        default:
            f.complete = false;
            return;
    }
}

void scanParams(const ParamList& params, Facts& f) {
    for (const auto& p : params) {
        if (!p) {
            f.complete = false;
            continue;
        }
        if (p->name) scanPatternDecl(*p->name, f);
        if (p->defaultValue) scanExpr(*p->defaultValue, f);
    }
}

void scanFunction(const FunctionDeclaration& fd, Facts& f) {
    if (!fd.name.empty()) ++f.decls[fd.name];
    // The parameters and the body live in a new frame: a name read here is
    // read in a deeper frame than a module-body declaration.
    const int saved = f.depth;
    const auto savedLoopBody = f.loopBodyStack;
    f.loopBodyStack.clear();
    ++f.depth;
    scanParams(fd.params, f);
    if (fd.body) scanStmt(*fd.body, f);
    f.depth = saved;
    f.loopBodyStack = savedLoopBody;
}

void scanArrow(const ArrowFunction& af, Facts& f) {
    const int saved = f.depth;
    const auto savedLoopBody = f.loopBodyStack;
    f.loopBodyStack.clear();
    ++f.depth;
    scanParams(af.params, f);
    if (!af.body) {
        f.complete = false;
        f.depth = saved;
        f.loopBodyStack = savedLoopBody;
        return;
    }
    if (auto* body = dynamic_cast<const Expr*>(af.body.get())) {
        scanExpr(*body, f);
    } else if (auto* body = dynamic_cast<const Stmt*>(af.body.get())) {
        scanStmt(*body, f);
    } else {
        f.complete = false;
    }
    f.depth = saved;
    f.loopBodyStack = savedLoopBody;
}

void scanExprList(const ExprList& xs, Facts& f) {
    for (const auto& x : xs) {
        if (x) scanExpr(*x, f);
    }
}

void scanObjectLiteral(const ObjectLiteral& ol, Facts& f) {
    for (const auto& prop : ol.properties) {
        if (!prop) continue;
        if (prop->computed && prop->key) scanExpr(*prop->key, f);
        if (prop->value) scanExpr(*prop->value, f);
    }
}

// Record a receiver read: a known mutator is a root write, a known reader
// only reads, and an unknown member may hand out or retain the receiver.
void scanReceiver(const std::string& name, const std::string& member,
                  Facts& f) {
    noteRead(name, f);
    bool mutates = false;
    if (!isKnownArrayMember(member, mutates)) {
        f.escaped.insert(name);
    } else if (mutates) {
        markRootWritten(name, f);
    }
}

void scanMemberExpr(const MemberExpr& m, Facts& f) {
    if (!m.object) {
        f.complete = false;
        return;
    }
    if (m.object->kind == NodeKind::Identifier) {
        scanReceiver(static_cast<const Identifier&>(*m.object).name, m.property, f);
        return;
    }
    scanExpr(*m.object, f);
}

void scanIndexExpr(const IndexExpr& ix, Facts& f) {
    if (!ix.object) {
        f.complete = false;
        return;
    }
    if (ix.object->kind == NodeKind::Identifier) {
        noteRead(static_cast<const Identifier&>(*ix.object).name, f);
    } else {
        scanExpr(*ix.object, f);
    }
    if (ix.index) scanExpr(*ix.index, f);
}

void scanCallee(const Expr& callee, Facts& f) {
    if (callee.kind != NodeKind::MemberExpr) {
        scanExpr(callee, f);
        return;
    }
    const auto& m = static_cast<const MemberExpr&>(callee);
    if (m.object && m.object->kind == NodeKind::Identifier) {
        scanReceiver(static_cast<const Identifier&>(*m.object).name, m.property, f);
        return;
    }
    if (m.object) scanExpr(*m.object, f);
}

void scanCallExpr(const CallExpr& c, Facts& f) {
    if (c.callee) scanCallee(*c.callee, f);
    scanExprList(c.arguments, f);
}

void scanNewExpr(const NewExpr& n, Facts& f) {
    if (n.callee) scanExpr(*n.callee, f);
    scanExprList(n.arguments, f);
}

void scanUnaryExpr(const UnaryExpr& u, Facts& f) {
    if (!u.operand) {
        f.complete = false;
        return;
    }
    if (u.op == UnaryOp::Delete) {
        writeTarget(*u.operand, f);
    } else {
        scanExpr(*u.operand, f);
    }
}

void scanUpdateExpr(const UpdateExpr& u, Facts& f) {
    if (!u.operand) {
        f.complete = false;
        return;
    }
    writeTarget(*u.operand, f);
}

void scanBinaryExpr(const BinaryExpr& b, Facts& f) {
    if (b.left) scanExpr(*b.left, f);
    if (b.right) scanExpr(*b.right, f);
}

void scanLogicalExpr(const LogicalExpr& l, Facts& f) {
    if (l.left) scanExpr(*l.left, f);
    if (l.right) scanExpr(*l.right, f);
}

void scanConditionalExpr(const ConditionalExpr& c, Facts& f) {
    if (c.condition) scanExpr(*c.condition, f);
    if (c.whenTrue) scanExpr(*c.whenTrue, f);
    if (c.whenFalse) scanExpr(*c.whenFalse, f);
}

void scanAssignmentExpr(const AssignmentExpr& a, Facts& f) {
    if (!a.target) {
        f.complete = false;
        return;
    }
    writeTarget(*a.target, f);
    if (a.value) scanExpr(*a.value, f);
}

// Literal leaves and single-child wrappers.
bool scanLeafOrWrapper(const Expr& e, Facts& f) {
    switch (e.kind) {
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
        case NodeKind::RegExpLiteral:
        case NodeKind::ThisExpr:
            return true;
        case NodeKind::SpreadElement: {
            const auto& sp = static_cast<const SpreadElement&>(e);
            if (sp.argument) scanExpr(*sp.argument, f);
            return true;
        }
        case NodeKind::WeakExpr: {
            const auto& w = static_cast<const WeakExpr&>(e);
            if (w.value) scanExpr(*w.value, f);
            return true;
        }
        case NodeKind::AwaitExpr: {
            const auto& a = static_cast<const AwaitExpr&>(e);
            if (a.argument) scanExpr(*a.argument, f);
            return true;
        }
        case NodeKind::RangeExpr: {
            const auto& r = static_cast<const RangeExpr&>(e);
            if (r.start) scanExpr(*r.start, f);
            if (r.end) scanExpr(*r.end, f);
            return true;
        }
        default:
            return false;
    }
}

void scanExpr(const Expr& e, Facts& f) {
    if (scanLeafOrWrapper(e, f)) return;
    switch (e.kind) {
        case NodeKind::Identifier: {
            const std::string& name = static_cast<const Identifier&>(e).name;
            f.escaped.insert(name);
            noteRead(name, f);
            return;
        }
        case NodeKind::TemplateLiteral:
            scanExprList(static_cast<const TemplateLiteral&>(e).expressions, f);
            return;
        case NodeKind::ArrayLiteral:
            scanExprList(static_cast<const ArrayLiteral&>(e).elements, f);
            return;
        case NodeKind::ObjectLiteral:
            scanObjectLiteral(static_cast<const ObjectLiteral&>(e), f);
            return;
        case NodeKind::MemberExpr:
            scanMemberExpr(static_cast<const MemberExpr&>(e), f);
            return;
        case NodeKind::IndexExpr:
            scanIndexExpr(static_cast<const IndexExpr&>(e), f);
            return;
        case NodeKind::CallExpr:
            scanCallExpr(static_cast<const CallExpr&>(e), f);
            return;
        case NodeKind::NewExpr:
            scanNewExpr(static_cast<const NewExpr&>(e), f);
            return;
        case NodeKind::UnaryExpr:
            scanUnaryExpr(static_cast<const UnaryExpr&>(e), f);
            return;
        case NodeKind::UpdateExpr:
            scanUpdateExpr(static_cast<const UpdateExpr&>(e), f);
            return;
        case NodeKind::BinaryExpr:
            scanBinaryExpr(static_cast<const BinaryExpr&>(e), f);
            return;
        case NodeKind::LogicalExpr:
            scanLogicalExpr(static_cast<const LogicalExpr&>(e), f);
            return;
        case NodeKind::ConditionalExpr:
            scanConditionalExpr(static_cast<const ConditionalExpr&>(e), f);
            return;
        case NodeKind::AssignmentExpr:
            scanAssignmentExpr(static_cast<const AssignmentExpr&>(e), f);
            return;
        case NodeKind::ArrowFunction:
            scanArrow(static_cast<const ArrowFunction&>(e), f);
            return;
        default:
            // Class bodies, imports and any future node kind: the walk cannot
            // see the whole unit, so no candidate is accepted.
            f.complete = false;
            return;
    }
}

void scanBlock(const BlockStatement& b, Facts& f) {
    // Every block of the unit, with the frame it sits in (0 is the module
    // frame, 1 a function or arrow body). The frame decides whether a
    // binding can be captured by a nested frame.
    f.blocks.push_back(&b);
    f.blockFrames.push_back(f.depth);
    f.blockLoopBody.push_back(f.loopBodyStack.empty()
                                  ? nullptr
                                  : f.loopBodyStack.back());
    // A binding inside a block is not a namespace-scope global, whatever the
    // frame it sits in.
    ++f.blockDepth;
    for (const auto& child : b.body) {
        if (child) scanStmt(*child, f);
    }
    --f.blockDepth;
}

void scanVariableDeclaration(const VariableDeclaration& vd, Facts& f) {
    for (const auto& d : vd.declarations) {
        if (!d) {
            f.complete = false;
            continue;
        }
        if (d->id) scanPatternDecl(*d->id, f);
        if (d->id && d->id->kind == NodeKind::Identifier) {
            const std::string& name =
                static_cast<const Identifier&>(*d->id).name;
            f.declSites[name] = d.get();
            if (freshArrayInit(d->init.get())) {
                f.freshArray.insert(name);
                f.freshArrayBindings[d->nodeId] = d.get();
            } else {
                f.freshArray.erase(name);
            }
        }
        if (d->init) scanExpr(*d->init, f);
    }
}

void scanEnumDeclaration(const EnumDeclaration& ed, Facts& f) {
    for (const auto& m : ed.members) {
        if (m && m->initializer) {
            f.complete = false;
            return;
        }
    }
}

void scanIfStatement(const IfStatement& is, Facts& f) {
    if (is.condition) scanExpr(*is.condition, f);
    if (is.thenBranch) scanStmt(*is.thenBranch, f);
    if (is.elseBranch) scanStmt(*is.elseBranch, f);
}

// Scan a loop body with the body block recorded as the innermost loop
// body (see `Facts::blockLoopBody`); a non-block body has no declarator
// block to attribute, so it records nothing.
void scanLoopBody(const Stmt* body, Facts& f) {
    if (!body) return;
    const bool isBlock = body->kind == NodeKind::BlockStatement;
    if (isBlock) {
        f.loopBodyStack.push_back(static_cast<const BlockStatement*>(body));
    }
    scanStmt(*body, f);
    if (isBlock) f.loopBodyStack.pop_back();
}

void scanWhileStatement(const WhileStatement& ws, Facts& f) {
    if (ws.condition) scanExpr(*ws.condition, f);
    scanLoopBody(ws.body.get(), f);
}

void scanDoWhileStatement(const DoWhileStatement& dw, Facts& f) {
    scanLoopBody(dw.body.get(), f);
    if (dw.condition) scanExpr(*dw.condition, f);
}

void scanForStatement(const ForStatement& fs, Facts& f) {
    if (fs.init) {
        if (fs.init->kind == NodeKind::VariableDeclaration) {
            scanStmt(static_cast<const Stmt&>(*fs.init), f);
        } else if (auto* init = dynamic_cast<const Expr*>(fs.init.get())) {
            scanExpr(*init, f);
        } else {
            f.complete = false;
        }
    }
    if (fs.condition) scanExpr(*fs.condition, f);
    if (fs.update) scanExpr(*fs.update, f);
    scanLoopBody(fs.body.get(), f);
}

void scanForEachStatement(const Node* left, const Expr* right,
                          const Stmt* body, Facts& f) {
    if (right) scanExpr(*right, f);
    if (left) {
        if (left->kind == NodeKind::VariableDeclaration) {
            scanStmt(static_cast<const Stmt&>(*left), f);
        } else if (left->kind == NodeKind::Identifier) {
            markWritten(static_cast<const Identifier&>(*left).name, f);
        } else if (left->kind == NodeKind::ArrayPattern ||
                   left->kind == NodeKind::ObjectPattern ||
                   left->kind == NodeKind::AssignmentPattern ||
                   left->kind == NodeKind::RestElement) {
            scanPatternWrite(*left, f);
        } else if (auto* target = dynamic_cast<const Expr*>(left)) {
            writeTarget(*target, f);
        } else {
            f.complete = false;
        }
    }
    scanLoopBody(body, f);
}

void scanSwitchStatement(const SwitchStatement& sw, Facts& f) {
    if (sw.discriminant) scanExpr(*sw.discriminant, f);
    for (const auto& c : sw.cases) {
        if (!c) continue;
        if (c->test) scanExpr(*c->test, f);
        for (const auto& child : c->statements) {
            if (child) scanStmt(*child, f);
        }
    }
}

void scanTryStatement(const TryStatement& ts, Facts& f) {
    if (ts.tryBlock) scanStmt(*ts.tryBlock, f);
    if (ts.handler) {
        if (ts.handler->param) {
            scanPatternDecl(*ts.handler->param, f);
        }
        if (ts.handler->body) scanStmt(*ts.handler->body, f);
    }
    if (ts.finallyBlock) scanStmt(*ts.finallyBlock, f);
}

void scanLabeledStatement(const LabeledStatement& ls, Facts& f) {
    if (ls.body) scanStmt(*ls.body, f);
}

void markExportedVariables(const VariableDeclaration& vd, Facts& f) {
    for (const auto& d : vd.declarations) {
        if (d && d->id && d->id->kind == NodeKind::Identifier) {
            f.escaped.insert(static_cast<const Identifier&>(*d->id).name);
        }
    }
}

void scanExportDeclaration(const ExportDeclaration& ed, Facts& f) {
    for (const auto& spec : ed.specifiers) {
        if (spec && !spec->local.empty()) {
            // Another module can mutate an exported array.
            f.escaped.insert(spec->local);
        }
    }
    if (ed.declaration) {
        if (ed.declaration->kind == NodeKind::VariableDeclaration) {
            markExportedVariables(
                static_cast<const VariableDeclaration&>(*ed.declaration), f);
        }
        scanStmt(*ed.declaration, f);
    }
    if (ed.defaultExpr) scanExpr(*ed.defaultExpr, f);
}

void scanForEachStmtNode(const Stmt& st, Facts& f) {
    const bool isOf = st.kind == NodeKind::ForOfStatement;
    const Node* left = isOf
        ? static_cast<const ForOfStatement&>(st).left.get()
        : static_cast<const ForInStatement&>(st).left.get();
    const Expr* right = isOf
        ? static_cast<const ForOfStatement&>(st).right.get()
        : static_cast<const ForInStatement&>(st).right.get();
    const Stmt* body = isOf
        ? static_cast<const ForOfStatement&>(st).body.get()
        : static_cast<const ForInStatement&>(st).body.get();
    scanForEachStatement(left, right, body, f);
}

void scanexpressionstatement(const expressionstatement& es, Facts& f) {
    if (es.expression) scanExpr(*es.expression, f);
}

void scanJumpArgument(const ExprPtr& arg, Facts& f) {
    if (arg) scanExpr(*arg, f);
}

void scanStmt(const Stmt& st, Facts& f) {
    switch (st.kind) {
        case NodeKind::EmptyStatement:
        case NodeKind::BreakStatement:
        case NodeKind::ContinueStatement:
            return;
        case NodeKind::expressionstatement:
            scanexpressionstatement(
                static_cast<const expressionstatement&>(st), f);
            return;
        case NodeKind::BlockStatement:
            scanBlock(static_cast<const BlockStatement&>(st), f);
            return;
        case NodeKind::VariableDeclaration:
            scanVariableDeclaration(static_cast<const VariableDeclaration&>(st), f);
            return;
        case NodeKind::FunctionDeclaration:
            scanFunction(static_cast<const FunctionDeclaration&>(st), f);
            return;
        case NodeKind::ClassDeclaration:
            // Methods can reach a unit local; class bodies are not walked.
            f.complete = false;
            return;
        case NodeKind::InterfaceDeclaration:
        case NodeKind::TypeAliasDeclaration:
            return;
        case NodeKind::EnumDeclaration:
            scanEnumDeclaration(static_cast<const EnumDeclaration&>(st), f);
            return;
        case NodeKind::IfStatement:
            scanIfStatement(static_cast<const IfStatement&>(st), f);
            return;
        case NodeKind::WhileStatement:
            scanWhileStatement(static_cast<const WhileStatement&>(st), f);
            return;
        case NodeKind::DoWhileStatement:
            scanDoWhileStatement(static_cast<const DoWhileStatement&>(st), f);
            return;
        case NodeKind::ForStatement:
            scanForStatement(static_cast<const ForStatement&>(st), f);
            return;
        case NodeKind::ForOfStatement:
        case NodeKind::ForInStatement:
            scanForEachStmtNode(st, f);
            return;
        case NodeKind::SwitchStatement:
            scanSwitchStatement(static_cast<const SwitchStatement&>(st), f);
            return;
        case NodeKind::ReturnStatement:
            scanJumpArgument(static_cast<const ReturnStatement&>(st).argument, f);
            return;
        case NodeKind::ThrowStatement:
            scanJumpArgument(static_cast<const ThrowStatement&>(st).argument, f);
            return;
        case NodeKind::TryStatement:
            scanTryStatement(static_cast<const TryStatement&>(st), f);
            return;
        case NodeKind::LabeledStatement:
            scanLabeledStatement(static_cast<const LabeledStatement&>(st), f);
            return;
        case NodeKind::ImportDeclaration:
            return;
        case NodeKind::ExportDeclaration:
            scanExportDeclaration(static_cast<const ExportDeclaration&>(st), f);
            return;
        default:
            f.complete = false;
            return;
    }
}

struct Candidate {
    const VariableDeclarator* d = nullptr;
    const IndexExpr* ix = nullptr;
    std::string arr;
    std::string name;
    // The frame the candidate is declared in.
    int depth = 0;
};

std::optional<Candidate> findCandidate(const BlockStatement& block,
                                       std::size_t index, const Facts& facts,
                                       int depth) {
    const Stmt* stmt = block.body[index].get();
    if (!stmt || stmt->kind != NodeKind::VariableDeclaration) {
        return std::nullopt;
    }
    const auto& vd = static_cast<const VariableDeclaration&>(*stmt);
    // Only a `const` binding becomes a reference. A `let` binding is a
    // mutable value in the ordinary lowering, and a `const E&` cannot be
    // passed to a `ref` parameter (`E&`), so a `let` candidate would turn a
    // program that compiles into one that does not. A `const E` value and a
    // `const E&` reference are interchangeable at every use site.
    if (vd.kind != VarKind::Const || vd.declarations.size() != 1) {
        return std::nullopt;
    }
    const auto& d = vd.declarations.front();
    if (!d || !d->id || d->id->kind != NodeKind::Identifier || !d->init ||
        d->init->kind != NodeKind::IndexExpr) {
        return std::nullopt;
    }
    // A declared type is admitted only when it is exactly the element type:
    // a wider annotation (`string | undefined`) is a different C++ type than
    // the element, so the reference spelling would not match the copying
    // one, and an exact-equal annotation spells identically to the inferred
    // binding. The equality check needs the generator's type tables, so it
    // lives in `analyzeArrayRefs` (and is mirrored by the emission guard).
    const auto& ix = static_cast<const IndexExpr&>(*d->init);
    if (!ix.object || ix.object->kind != NodeKind::Identifier || !ix.index) {
        return std::nullopt;
    }
    const std::string& name = static_cast<const Identifier&>(*d->id).name;
    const std::string& arr = static_cast<const Identifier&>(*ix.object).name;
    if (name == arr) return std::nullopt;
    const auto decl = facts.decls.find(name);
    if (decl == facts.decls.end() || decl->second != 1) return std::nullopt;
    if (facts.written.count(name) != 0) return std::nullopt;
    if (facts.rootWritten.count(name) != 0) return std::nullopt;
    // The binding must be declared in this frame, and it must be read only
    // in this frame: a read in a deeper frame is a capture, and a capture can
    // outlive the array the reference points into.
    const auto declFrame = facts.declFrame.find(name);
    if (declFrame == facts.declFrame.end() || declFrame->second != depth) {
        return std::nullopt;
    }
    const auto reads = facts.reads.find(name);
    if (reads != facts.reads.end() &&
        (reads->second.min != depth || reads->second.max != depth)) {
        return std::nullopt;
    }
    Candidate c;
    c.d = d.get();
    c.ix = &ix;
    c.arr = arr;
    c.name = name;
    c.depth = depth;
    return c;
}

bool candidateFactsSafe(const Candidate& c, const Facts& facts) {
    const auto arrDecl = facts.decls.find(c.arr);
    if (arrDecl == facts.decls.end() || arrDecl->second != 1) return false;
    if (facts.freshArray.count(c.arr) == 0) return false;
    if (facts.mutated.count(c.arr) != 0) return false;
    if (facts.escaped.count(c.arr) != 0) return false;
    if (facts.written.count(c.arr) != 0) return false;
    // The array must outlive the reference. A namespace-scope global outlives
    // every frame in the unit; otherwise the array must live in the same frame
    // as the candidate, so that its scope encloses the candidate's scope. An
    // array in an outer frame could die while the candidate's frame lives on
    // (a nested function kept past the outer call), so that case is rejected.
    if (facts.globals.count(c.arr) == 0) {
        const auto arrFrame = facts.declFrame.find(c.arr);
        if (arrFrame == facts.declFrame.end() || arrFrame->second != c.depth) {
            return false;
        }
    }
    return true;
}

// The element shape gate: scalars, plus handles under the counted-handle
// spelling check in `isHandleElement`. Handles get no weaker facts proof --
// `candidateFactsSafe` (fresh literal, never mutated, never escaped, never
// written) and the frame checks in `findCandidate` apply unchanged, which is
// what makes binding the slot instead of a snapshot copy sound for them.
bool candidateTypeSafe(const Type& arrType) {
    if (arrType.kind != TypeKind::Array) return false;
    CppInfo ec;
    if (!arrayElementInfo(arrayElemOf(arrType), ec) || !ec.representable) {
        return false;
    }
    return isScalarElement(ec.shape) || isHandleElement(ec);
}

// The region scan for the region-scoped admission: walks the statements
// after the candidate declarator in its enclosing block and rejects on
// anything that could write the container slot, reach the container
// through an alias, or suspend while the reference is live. Binding
// identity (not names) decides every check, so shadowing cannot smuggle
// a write past it. Besides allowlisted methods on the candidate itself,
// the same methods are admitted on a proven-fresh other binding
// (`provenFreshArrays`: array-literal declarator, never plain-written
// in the unit, see `analyzeArrayRefs`): that storage was allocated by
// the literal and cannot alias the container's, so pushing to it (the
// traversal queue shape) cannot move the borrowed slot. Plain writes
// to such a binding inside the region reject as well. Unbound `Math.*`
// member calls are admitted as pure (see `isMathCall` below): they can
// neither reseat the slot nor mutate the container, and their
// arguments remain subject to every check in this scan.
class RegionBorrowScan final : public detail::StructuralWalk {
public:
    RegionBorrowScan(const SemaResult& sema, std::uint32_t container,
                     std::uint32_t candidate,
                     const std::unordered_set<std::uint32_t>& provenFreshArrays,
                     std::function<bool(const std::string&)> hasValueBinding)
        : sema_(sema),
          container_(container),
          candidate_(candidate),
          provenFreshArrays_(provenFreshArrays),
          hasValueBinding_(std::move(hasValueBinding)) {}

    bool ok = true;

protected:
    std::optional<std::uint32_t> bindingOf(const Identifier& id) const {
        const auto it = sema_.resolvedBindings.find(id.nodeId);
        return it == sema_.resolvedBindings.end()
                   ? std::nullopt
                   : std::optional<std::uint32_t>(it->second);
    }

    bool reject() {
        ok = false;
        return true;  // true stops the whole walk
    }

    // Only non-callback mutators may run on the candidate binding or a
    // proven-fresh other binding: a callback-taking method
    // (map/forEach/sort-with-comparator/...) could write the container
    // from user code while the reference is live.
    static bool allowedMutatorMethod(const std::string& property) {
        static const std::unordered_set<std::string> kAllowed = {
            "push", "pop", "shift", "unshift", "splice", "fill", "reverse",
            "copyWithin"};
        return kAllowed.count(property) != 0;
    }

    // The unbound `Math` namespace test, reused exactly from the
    // snapshot scans in emit/control/control.cpp (`callAllowed`'s Math
    // tail and PureLeafFunctionScan's `isMathRoot`/`mathCallAllowed`):
    // a non-optional member call whose receiver is the plain `Math`
    // identifier, resolving to no user binding, with no value binding
    // for the name in the unit. The receiver must be the identifier
    // itself — not the root of a longer member chain — so `Math.a.b()`
    // stays rejected (the stricter of the two snapshot spellings).
    // Admission returns false from `onNode`, so the walk still descends
    // into the arguments and every other region check applies there.
    bool isMathCall(const CallExpr& call) const {
        if (call.optional || !call.callee ||
            call.callee->kind != NodeKind::MemberExpr) {
            return false;
        }
        const auto& member = static_cast<const MemberExpr&>(*call.callee);
        if (member.optional || !member.object ||
            member.object->kind != NodeKind::Identifier) {
            return false;
        }
        const auto& id = static_cast<const Identifier&>(*member.object);
        return id.name == "Math" && !bindingOf(id) &&
               (!hasValueBinding_ || !hasValueBinding_("Math"));
    }

    bool onNode(const Node& node) override {
        if (!ok) return true;
        switch (node.kind) {
            case NodeKind::IndexExpr: {
                const auto& ix = static_cast<const IndexExpr&>(node);
                if (ix.object && ix.object->kind == NodeKind::Identifier &&
                    bindingOf(static_cast<const Identifier&>(*ix.object)) ==
                        container_) {
                    containerReadOk_ = true;
                }
                return false;
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(node);
                if (!c.optional && c.callee &&
                    c.callee->kind == NodeKind::MemberExpr) {
                    const auto& m =
                        static_cast<const MemberExpr&>(*c.callee);
                    if (!m.optional && m.object &&
                        m.object->kind == NodeKind::Identifier &&
                        allowedMutatorMethod(m.property)) {
                        const auto receiver =
                            bindingOf(static_cast<const Identifier&>(*m.object));
                        if (receiver &&
                            (*receiver == candidate_ ||
                             (*receiver != container_ &&
                              *receiver != candidate_ &&
                              provenFreshArrays_.count(*receiver) != 0))) {
                            return false;
                        }
                    }
                }
                if (isMathCall(c)) return false;
                return reject();
            }
            case NodeKind::NewExpr:
            case NodeKind::AwaitExpr:
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
                return reject();
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(node);
                if (a.target) {
                    if (const Identifier* root = rootIdentifier(*a.target);
                        root && bindingOf(*root) == container_) {
                        return reject();
                    }
                }
                return false;
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(node);
                if (u.operand) {
                    if (const Identifier* root = rootIdentifier(*u.operand);
                        root && bindingOf(*root) == container_) {
                        return reject();
                    }
                }
                return false;
            }
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(node);
                if (u.op == UnaryOp::Delete && u.operand) {
                    if (const Identifier* root = rootIdentifier(*u.operand);
                        root && bindingOf(*root) == container_) {
                        return reject();
                    }
                }
                return false;
            }
            default:
                return false;
        }
    }

    // A read of the container is admitted only as the object of an index
    // expression (the slot read itself, armed by onNode above); any other
    // read hands the container value to the reader and is rejected.
    void readIdentifier(const Identifier& id) override {
        if (bindingOf(id) == container_) {
            if (containerReadOk_) {
                containerReadOk_ = false;
                return;
            }
            ok = false;
        }
    }

    void writeIdentifier(const Identifier& id) override {
        const auto binding = bindingOf(id);
        if (binding &&
            (*binding == container_ || *binding == candidate_ ||
             provenFreshArrays_.count(*binding) != 0)) {
            ok = false;
        }
    }

private:
    const SemaResult& sema_;
    std::uint32_t container_;
    std::uint32_t candidate_;
    const std::unordered_set<std::uint32_t>& provenFreshArrays_;
    std::function<bool(const std::string&)> hasValueBinding_;
    bool containerReadOk_ = false;
};

// Region-scoped facts for the second admission: the container is declared
// once and outlives the reference (namespace global, or same frame as the
// candidate), and the region scan finds no disqualifying construct after
// the declarator in its enclosing block.
bool regionFactsSafe(const Candidate& c, const Facts& facts,
                     const SemaResult& sema, const BlockStatement& block,
                     std::size_t index,
                     const std::unordered_set<std::uint32_t>& provenFreshArrays,
                     const std::function<bool(const std::string&)>&
                         hasValueBinding) {
    const auto arrDecl = facts.decls.find(c.arr);
    if (arrDecl == facts.decls.end() || arrDecl->second != 1) return false;
    if (facts.globals.count(c.arr) == 0) {
        const auto arrFrame = facts.declFrame.find(c.arr);
        if (arrFrame == facts.declFrame.end() || arrFrame->second != c.depth) {
            return false;
        }
    }
    const auto containerBinding =
        sema.resolvedBindings.find(c.ix->object->nodeId);
    if (containerBinding == sema.resolvedBindings.end()) {
        return false;
    }
    RegionBorrowScan scan(sema, containerBinding->second, c.d->nodeId,
                         provenFreshArrays, hasValueBinding);
    for (std::size_t i = index + 1; i < block.body.size(); ++i) {
        if (block.body[i]) scan.walk(*block.body[i]);
        if (!scan.ok) return false;
    }
    return scan.ok;
}

// Shape-only finder for the region-scoped admission. Unlike
// `findCandidate`, qualification is keyed by binding identity, not by
// name: two loop bodies may each declare `const queue` (the mailbox
// shape), and the name-based facts would conflate them. The candidate
// binding's plain writes and read frame range are recorded separately
// by BindingUseScan below; the container keeps the name-uniqueness
// requirement in regionFactsSafe, which is precise when the name is
// unique unit-wide.
std::optional<Candidate> findRegionCandidate(const BlockStatement& block,
                                             std::size_t index,
                                             const SemaResult& sema,
                                             int depth) {
    const Stmt* stmt = block.body[index].get();
    if (!stmt || stmt->kind != NodeKind::VariableDeclaration) {
        return std::nullopt;
    }
    const auto& vd = static_cast<const VariableDeclaration&>(*stmt);
    if (vd.kind != VarKind::Const || vd.declarations.size() != 1) {
        return std::nullopt;
    }
    const auto& d = vd.declarations.front();
    if (!d || !d->id || d->id->kind != NodeKind::Identifier || !d->init ||
        d->init->kind != NodeKind::IndexExpr) {
        return std::nullopt;
    }
    const auto& ix = static_cast<const IndexExpr&>(*d->init);
    if (ix.optional || !ix.object ||
        ix.object->kind != NodeKind::Identifier || !ix.index) {
        return std::nullopt;
    }
    // The candidate's binding id is its declarator node id (the same
    // keying RollingConstEnv uses); the container's comes from the use
    // site's resolved binding.
    const auto contBinding = sema.resolvedBindings.find(ix.object->nodeId);
    if (contBinding == sema.resolvedBindings.end() ||
        d->nodeId == contBinding->second) {
        return std::nullopt;
    }
    Candidate c;
    c.d = d.get();
    c.ix = &ix;
    c.arr = static_cast<const Identifier&>(*ix.object).name;
    c.name = static_cast<const Identifier&>(*d->id).name;
    c.depth = depth;
    return c;
}

// Whole-unit use facts for region candidates, by binding identity:
// plain writes (rebinding) and the frame range reads occur in. Root
// writes (`queue.push(...)`, `queue[0] = ...`) are deliberately not
// recorded: for handle elements they mutate the shared inner storage
// identically under a copy or a reference, and RegionBorrowScan bounds
// which of them may occur inside the region.
class BindingUseScan final : public detail::StructuralWalk {
public:
    BindingUseScan(const SemaResult& sema,
                   std::unordered_set<std::uint32_t> tracked)
        : sema_(sema), tracked_(std::move(tracked)) {}

    std::unordered_set<std::uint32_t> writtenPlain;
    // Tracked bindings written through a rooted member/index path
    // (`tracked.field = ...`, `tracked[i]++`, `delete tracked.field`):
    // the field lane's cell proxy counts these with plain writes.
    std::unordered_set<std::uint32_t> rootedWritten;
    std::unordered_map<std::uint32_t, FrameRange> reads;
    // StructuralWalk never descends into AsExpr/NonNullExpr operands
    // (structural_walk.cpp's default returns at the wrapper), so a
    // plain write or a deeper-frame read hidden inside `as`/`!` is
    // invisible above. Presence anywhere in the unit therefore
    // poisons every fact this scan collected (the lane-3 wholesale
    // rejection in escape_analysis.cpp): consumers must check this
    // flag and reject rather than trust writtenPlain/reads.
    bool sawAsOrNonNull = false;
    // Declaration frame per tracked binding (declarator node id for
    // variables, parameter node id for plain parameters), recorded for
    // the identifier-alias lane's lifetime check: a source declared in
    // the candidate's own frame outlives the candidate's block.
    std::unordered_map<std::uint32_t, int> declFrame;
    // Plain parameters spelled as references (`ref`): their storage is
    // the caller's slot, never the callee's own, so a write through a
    // second alias of that slot is invisible to binding-keyed scans.
    std::unordered_set<std::uint32_t> refParams;
    // Every parameter default expression; defaults evaluate at call
    // time in the enclosing scope (the walk visits them there, so a
    // mention records as an enclosing-frame read and a frame-range
    // check alone would miss the capture).
    std::vector<const Expr*> paramDefaults;

protected:
    void enterFrame(const Node&, const ParamList* params) override {
        ++depth_;
        if (params == nullptr) return;
        for (const auto& p : *params) {
            if (!p) continue;
            if (tracked_.count(p->nodeId) != 0) {
                declFrame.emplace(p->nodeId, depth_);
            }
            if (p->isRef) refParams.insert(p->nodeId);
            if (p->defaultValue) {
                paramDefaults.push_back(p->defaultValue.get());
            }
        }
    }
    void leaveFrame() override { --depth_; }

    void boundDeclarator(const VariableDeclarator& d) override {
        if (tracked_.count(d.nodeId) != 0) {
            declFrame.emplace(d.nodeId, depth_);
        }
    }

    void readIdentifier(const Identifier& id) override {
        if (const auto b = bindingOf(id);
            b && tracked_.count(*b) != 0) {
            reads[*b].add(depth_);
        }
    }

    void writeIdentifier(const Identifier& id) override {
        if (const auto b = bindingOf(id);
            b && tracked_.count(*b) != 0) {
            writtenPlain.insert(*b);
        }
    }

    void noteRootedWrite(const Expr* target) {
        if (target == nullptr) return;
        const Identifier* root = rootIdentifier(*target);
        if (root == nullptr) return;
        if (const auto b = bindingOf(*root);
            b && tracked_.count(*b) != 0) {
            rootedWritten.insert(*b);
        }
    }

    bool onNode(const Node& node) override {
        if (!sawAsOrNonNull &&
            (node.kind == NodeKind::AsExpr ||
             node.kind == NodeKind::NonNullExpr)) {
            // Stop the walk: every fact stays as collected so far and
            // `sawAsOrNonNull` makes consumers reject outright, so no
            // later fact can be trusted to complete the picture.
            sawAsOrNonNull = true;
            return true;
        }
        switch (node.kind) {
            case NodeKind::AssignmentExpr:
                noteRootedWrite(
                    static_cast<const AssignmentExpr&>(node).target.get());
                break;
            case NodeKind::UpdateExpr:
                noteRootedWrite(
                    static_cast<const UpdateExpr&>(node).operand.get());
                break;
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(node);
                if (u.op == UnaryOp::Delete) noteRootedWrite(u.operand.get());
                break;
            }
            default:
                break;
        }
        return false;
    }

private:
    std::optional<std::uint32_t> bindingOf(const Identifier& id) const {
        const auto it = sema_.resolvedBindings.find(id.nodeId);
        return it == sema_.resolvedBindings.end()
                   ? std::nullopt
                   : std::optional<std::uint32_t>(it->second);
    }

    const SemaResult& sema_;
    std::unordered_set<std::uint32_t> tracked_;
    int depth_ = 0;
};

// The binding ids of every variable declarator in the unit (the
// `boundDeclarator` hook fires for block, for-header and for-of/in
// declarators): the "declared in this unit" half of the other-receiver
// call allowance in `analyzeArrayRefs`. Parameters are deliberately not
// collected into `declared`, so a parameter receiver never qualifies
// there. The same walk also records, for the field lane: each
// declarator's declaration kind and frame depth (a plain write in a
// field region is admitted only to a same-frame let/const declared
// after the candidate; see FieldRegionBorrowScan), every parameter
// binding id, and every same-unit class's accessor names and base
// class (the registry is rebuilt only after `analyzeArrayRefs` runs,
// so same-unit accessors are invisible to it at this stage).
class DeclaredBindingScan final : public detail::StructuralWalk {
public:
    std::unordered_set<std::uint32_t> declared;
    // Declarator id -> declaration kind, for VariableDeclaration
    // statements (for-header declarators are reached only through
    // `boundDeclarator`, so they stay absent here and fail closed).
    std::unordered_map<std::uint32_t, VarKind> declaratorKinds;
    // Declarator id -> frame depth of its declaration (0 = module).
    std::unordered_map<std::uint32_t, int> declaratorFrames;
    // Declarator id -> initializer expression (for-header declarators
    // included via boundDeclarator): the other-receiver allowance
    // requires a literal builtin `new Map()`/`new Set()` construction.
    std::unordered_map<std::uint32_t, const Expr*> declaratorInits;
    // Every parameter binding id in the unit.
    std::unordered_set<std::uint32_t> parameters;
    // Class name -> accessor (`get`/`set`) member names declared
    // directly on it; every collected class gets an entry (possibly
    // empty), so membership also proves the class is declared here.
    std::unordered_map<std::string, std::unordered_set<std::string>>
        classAccessors;
    // Class name -> direct base class name ("" when none is named).
    std::unordered_map<std::string, std::string> classBase;

protected:
    void enterFrame(const Node&, const ParamList* params) override {
        ++depth_;
        if (params == nullptr) return;
        for (const auto& p : *params) {
            if (p) parameters.insert(p->nodeId);
        }
    }
    void leaveFrame() override { --depth_; }

    void boundDeclarator(const VariableDeclarator& d) override {
        declared.insert(d.nodeId);
        declaratorFrames.emplace(d.nodeId, depth_);
        if (d.init) declaratorInits.emplace(d.nodeId, d.init.get());
    }

    void noteVarDeclKinds(const VariableDeclaration& vd) {
        for (const auto& d : vd.declarations) {
            if (d) declaratorKinds[d->nodeId] = vd.kind;
        }
    }

    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::VariableDeclaration) {
            noteVarDeclKinds(static_cast<const VariableDeclaration&>(node));
        } else if (node.kind == NodeKind::ForStatement) {
            // For-header declarators reach `boundDeclarator` without
            // an onNode visit of their own declaration node.
            const auto& f = static_cast<const ForStatement&>(node);
            if (f.init &&
                f.init->kind == NodeKind::VariableDeclaration) {
                noteVarDeclKinds(
                    static_cast<const VariableDeclaration&>(*f.init));
            }
        } else if (node.kind == NodeKind::ForOfStatement ||
                   node.kind == NodeKind::ForInStatement) {
            const Node* left =
                node.kind == NodeKind::ForOfStatement
                    ? static_cast<const ForOfStatement&>(node).left.get()
                    : static_cast<const ForInStatement&>(node).left.get();
            if (left != nullptr &&
                left->kind == NodeKind::VariableDeclaration) {
                noteVarDeclKinds(
                    static_cast<const VariableDeclaration&>(*left));
            }
        } else if (node.kind == NodeKind::ClassDeclaration) {
            const auto& cd = static_cast<const ClassDeclaration&>(node);
            if (cd.name.empty()) return false;
            auto& accessors = classAccessors[cd.name];
            for (const auto& member : cd.members) {
                if (!member ||
                    member->kind != NodeKind::AccessorDeclaration) {
                    continue;
                }
                const auto& acc =
                    static_cast<const AccessorDeclaration&>(*member);
                const std::string name =
                    classMemberName(acc.key.get(), acc.computed);
                if (!name.empty()) accessors.insert(name);
            }
            std::string base;
            if (cd.extendsType &&
                cd.extendsType->kind == NodeKind::NamedType) {
                base = static_cast<const NamedType&>(*cd.extendsType).name;
            } else if (cd.extendsExpr &&
                       cd.extendsExpr->kind == NodeKind::Identifier) {
                base =
                    static_cast<const Identifier&>(*cd.extendsExpr).name;
            }
            classBase.emplace(cd.name, std::move(base));
        }
        return false;
    }

private:
    int depth_ = 0;
};

// The loop-body scan for the scalar loop-region admission (see the
// header note): walks the whole innermost loop body block containing
// the declarator -- before it and after it alike -- and rejects anything
// that could write the container slot or the candidate's borrowed slot,
// hand the container to a reader, suspend, or run code this scan cannot
// bound while the reference is live. Binding identity decides every
// check. Admitted calls are exactly the three narrow allowances of the
// header note; `otherCallOk_` (built in `analyzeArrayRefs`, where the
// generator's type tables are available) decides the third, and any
// reliance on it is recorded in `usedOtherCall_` for the capture
// condition in `scalarLoopFactsSafe`.
class ScalarLoopBorrowScan final : public detail::StructuralWalk {
public:
    using OtherCallOk =
        std::function<bool(const Identifier&, const std::string&)>;

    ScalarLoopBorrowScan(const SemaResult& sema, std::uint32_t container,
                         std::uint32_t candidate, OtherCallOk otherCallOk,
                         const DeclaredBindingScan* declared = nullptr)
        : sema_(sema),
          container_(container),
          candidate_(candidate),
          otherCallOk_(std::move(otherCallOk)),
          declared_(declared) {}

    bool ok = true;
    // Set when an other-receiver call (allowance three) was admitted.
    bool usedOtherCall_ = false;

protected:
    std::optional<std::uint32_t> bindingOf(const Identifier& id) const {
        const auto it = sema_.resolvedBindings.find(id.nodeId);
        return it == sema_.resolvedBindings.end()
                   ? std::nullopt
                   : std::optional<std::uint32_t>(it->second);
    }

    bool reject() {
        ok = false;
        return true;  // true stops the whole walk
    }

    // The receiver type of a member access, from sema's per-node types
    // first and the binding's symbol type second (mirrors
    // FieldRegionBorrowScan::receiverType). Unknown and error types
    // yield nothing (the caller then rejects).
    std::optional<Type> receiverTypeOf(const Expr& object) const {
        if (const Type* t = sema_.typeOf(object.nodeId);
            t != nullptr && !t->isUnknown() && !t->isError()) {
            return *t;
        }
        if (object.kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(object);
            if (const auto b = bindingOf(id)) {
                const auto it = sema_.symbols.find(*b);
                if (it != sema_.symbols.end() && !it->second.type.isUnknown() &&
                    !it->second.type.isError()) {
                    return it->second.type;
                }
            }
        }
        return std::nullopt;
    }

    // Does `property` resolve to a get/set accessor on class `name`?
    // Same-unit declarations (via `declared_`) first, then the
    // cross-unit registry; any accessor rejects, no purity check.
    // Mirrors FieldRegionBorrowScan::resolvesToAccessor. Without
    // `declared_`, a class with no registered model rejects
    // fail-closed (its member could be an unseen getter).
    bool resolvesToAccessor(const std::string& name,
                            const std::string& property) const {
        if (declared_ != nullptr) {
            std::string current = name;
            bool unknownBase = false;
            for (int guard = 0; guard < 64 && !current.empty(); ++guard) {
                const auto it = declared_->classAccessors.find(current);
                if (it != declared_->classAccessors.end()) {
                    if (it->second.count(property) != 0) return true;
                    const auto base = declared_->classBase.find(current);
                    current = base != declared_->classBase.end()
                                  ? base->second
                                  : std::string();
                    continue;
                }
                unknownBase = guard > 0;
                break;
            }
            if (const ClassModel* model =
                    ModelRegistry::get().classByName(name);
                model != nullptr) {
                return findClassAccessor(*model, property, /*getter=*/true) !=
                           nullptr ||
                       findClassAccessor(*model, property, /*getter=*/false) !=
                           nullptr;
            }
            return unknownBase;
        }
        const ClassModel* model = ModelRegistry::get().classByName(name);
        if (model == nullptr) return true;  // unknown class: fail closed
        return findClassAccessor(*model, property, /*getter=*/true) !=
                   nullptr ||
               findClassAccessor(*model, property, /*getter=*/false) !=
                   nullptr;
    }

    bool classKnownHere(const std::string& name) const {
        if (declared_ != nullptr &&
            declared_->classAccessors.count(name) != 0) {
            return true;
        }
        return ModelRegistry::get().classByName(name) != nullptr;
    }

    // A member read on a binding other than the container: admitted
    // only when the receiver type resolves and the property is no
    // accessor on its class -- a getter is user code with no
    // CallExpr node, and it could shrink the container while the
    // borrowed slot is live. Non-class receivers dispatch no user
    // accessors. Unknown, error and ambient receivers reject.
    bool thirdMemberOk(const MemberExpr& m) const {
        if (!m.object) return false;
        const std::optional<Type> rt = receiverTypeOf(*m.object);
        if (!rt) return false;
        if (rt->kind == TypeKind::Object && rt->name == "$ambient") {
            return false;
        }
        const Type stripped = stripNullish(*rt);
        if (stripped.kind != TypeKind::Class) return true;
        if (!classKnownHere(stripped.name)) return false;
        return !resolvesToAccessor(stripped.name, m.property);
    }

    // The iterated expression of a nested for-of runs no user
    // iterator protocol in cp3: admitted only for the builtin
    // iterable shapes (array, string, Map/Set); anything else --
    // including an unresolvable type -- rejects, so the admission
    // never silently depends on the iterable restriction.
    bool iterableOk(const Expr* e) const {
        if (e == nullptr) return false;
        const Type* t = sema_.typeOf(e->nodeId);
        if (t == nullptr || t->isUnknown() || t->isError()) return false;
        const Type stripped = stripNullish(*t);
        if (stripped.kind == TypeKind::Array ||
            stripped.kind == TypeKind::String) {
            return true;
        }
        return stripped.kind == TypeKind::Class &&
               (stripped.name == "Map" || stripped.name == "Set");
    }

    // Known array members that only read, take no callback, and hand
    // out no view of the receiver: callable on the container itself.
    static bool containerReaderMethod(const std::string& property) {
        static const std::unordered_set<std::string> kReaders = {
            "at", "includes", "indexOf", "lastIndexOf", "binarySearch",
            "join", "slice", "concat", "flat", "toString", "toSorted",
            "toReversed"};
        return kReaders.count(property) != 0;
    }

    // A method name that must never run on the scalar candidate: the
    // known array mutators (through a borrowed scalar slot they would
    // write the container, where the copying binding's private value
    // would absorb the call) and the callback-taking readers (user code
    // would run while the reference is live).
    static bool candidateCallDenied(const std::string& property) {
        bool mutates = false;
        if (isKnownArrayMember(property, mutates) && mutates) return true;
        static const std::unordered_set<std::string> kCallbacks = {
            "forEach", "map", "filter", "reduce", "reduceRight", "find",
            "findIndex", "some", "every", "flatMap"};
        return kCallbacks.count(property) != 0;
    }

    // A binding-pattern write target with a member/index leaf anywhere:
    // such a leaf is a rooted write, which this scan rejects for every
    // root (see the AssignmentExpr case).
    static bool patternHasRootedLeaf(const Node& target) {
        switch (target.kind) {
            case NodeKind::Identifier:
                return false;
            case NodeKind::AssignmentPattern: {
                const auto& ap = static_cast<const AssignmentPattern&>(target);
                return ap.left == nullptr || patternHasRootedLeaf(*ap.left);
            }
            case NodeKind::RestElement: {
                const auto& re = static_cast<const RestElement&>(target);
                return re.argument == nullptr ||
                       patternHasRootedLeaf(*re.argument);
            }
            case NodeKind::ArrayPattern: {
                const auto& ap = static_cast<const ArrayPattern&>(target);
                for (const auto& el : ap.elements) {
                    if (el && patternHasRootedLeaf(*el)) return true;
                }
                return ap.rest && patternHasRootedLeaf(*ap.rest);
            }
            case NodeKind::ObjectPattern: {
                const auto& op = static_cast<const ObjectPattern&>(target);
                for (const auto& prop : op.properties) {
                    if (prop && prop->value &&
                        patternHasRootedLeaf(*prop->value)) {
                        return true;
                    }
                }
                return op.rest && patternHasRootedLeaf(*op.rest);
            }
            default:
                return true;
        }
    }

    bool onNode(const Node& node) override {
        if (!ok) return true;
        switch (node.kind) {
            case NodeKind::IndexExpr: {
                const auto& ix = static_cast<const IndexExpr&>(node);
                if (ix.object && ix.object->kind == NodeKind::Identifier &&
                    bindingOf(static_cast<const Identifier&>(*ix.object)) ==
                        container_) {
                    containerReadOk_ = true;
                }
                return false;
            }
            case NodeKind::MemberExpr: {
                const auto& m = static_cast<const MemberExpr&>(node);
                if (m.object && m.object->kind == NodeKind::Identifier &&
                    bindingOf(static_cast<const Identifier&>(*m.object)) ==
                        container_) {
                    // Only `length` and the known non-callback readers
                    // may read the container as a member receiver; any
                    // other member hands the container (or a view of it)
                    // to the reader.
                    if (m.property == "length" ||
                        containerReaderMethod(m.property)) {
                        containerReadOk_ = true;
                        return false;
                    }
                    return reject();
                }
                // Any other member read: a getter on a third binding
                // (or an element of one) is user code that could
                // shrink the container while the borrowed slot is
                // live. Admit only accessor-free class data fields
                // and non-class receivers (thirdMemberOk).
                return thirdMemberOk(m) ? false : reject();
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(node);
                if (c.optional || !c.callee ||
                    c.callee->kind != NodeKind::MemberExpr) {
                    return reject();
                }
                const auto& m = static_cast<const MemberExpr&>(*c.callee);
                if (m.optional || !m.object ||
                    m.object->kind != NodeKind::Identifier) {
                    return reject();
                }
                const auto& recvId =
                    static_cast<const Identifier&>(*m.object);
                const auto recvBinding = bindingOf(recvId);
                if (!recvBinding) return reject();
                if (*recvBinding == container_) {
                    return containerReaderMethod(m.property) ? false
                                                             : reject();
                }
                if (*recvBinding == candidate_) {
                    return candidateCallDenied(m.property) ? reject()
                                                           : false;
                }
                if (otherCallOk_ && otherCallOk_(recvId, m.property)) {
                    usedOtherCall_ = true;
                    return false;
                }
                return reject();
            }
            case NodeKind::NewExpr:
            case NodeKind::AwaitExpr:
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
                return reject();
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(node);
                if (!a.target) return reject();
                if (a.target->kind == NodeKind::Identifier) {
                    return false;  // writeIdentifier judges tracked ids
                }
                if ((a.target->kind == NodeKind::ArrayPattern ||
                     a.target->kind == NodeKind::ObjectPattern ||
                     a.target->kind == NodeKind::AssignmentPattern ||
                     a.target->kind == NodeKind::RestElement) &&
                    !patternHasRootedLeaf(*a.target)) {
                    return false;
                }
                // Any member/index-rooted write, at any root: a field
                // store on a third binding can run a setter, and a rooted
                // write on the container or candidate rewrites the
                // borrowed slot where a copy's own value would change.
                return reject();
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(node);
                if (!u.operand ||
                    u.operand->kind != NodeKind::Identifier) {
                    return reject();
                }
                return false;  // writeIdentifier judges tracked ids
            }
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(node);
                return u.op == UnaryOp::Delete ? reject() : false;
            }
            case NodeKind::ForOfStatement: {
                const auto& f = static_cast<const ForOfStatement&>(node);
                if (f.isAwait) return reject();
                if (!iterableOk(f.right.get())) return reject();
                if (!f.left ||
                    f.left->kind == NodeKind::VariableDeclaration ||
                    f.left->kind == NodeKind::Identifier) {
                    return false;
                }
                if ((f.left->kind == NodeKind::ArrayPattern ||
                     f.left->kind == NodeKind::ObjectPattern ||
                     f.left->kind == NodeKind::AssignmentPattern ||
                     f.left->kind == NodeKind::RestElement) &&
                    !patternHasRootedLeaf(*f.left)) {
                    return false;
                }
                return reject();
            }
            case NodeKind::ForInStatement: {
                const auto& f = static_cast<const ForInStatement&>(node);
                if (!f.left ||
                    f.left->kind == NodeKind::VariableDeclaration ||
                    f.left->kind == NodeKind::Identifier) {
                    return false;
                }
                if ((f.left->kind == NodeKind::ArrayPattern ||
                     f.left->kind == NodeKind::ObjectPattern ||
                     f.left->kind == NodeKind::AssignmentPattern ||
                     f.left->kind == NodeKind::RestElement) &&
                    !patternHasRootedLeaf(*f.left)) {
                    return false;
                }
                return reject();
            }
            default:
                return false;
        }
    }

    // Mirrors RegionBorrowScan: a read of the container is admitted only
    // as the object of an index expression or of an allowed member read
    // (armed by onNode above); any other read hands the container value
    // to the reader and is rejected. Reads of the candidate and of other
    // bindings are plain value reads and are admitted here (the
    // candidate's frame range is BindingUseScan's check).
    void readIdentifier(const Identifier& id) override {
        if (bindingOf(id) == container_) {
            if (containerReadOk_) {
                containerReadOk_ = false;
                return;
            }
            ok = false;
        }
    }

    void writeIdentifier(const Identifier& id) override {
        const auto binding = bindingOf(id);
        if (binding &&
            (*binding == container_ || *binding == candidate_)) {
            ok = false;
        }
    }

private:
    const SemaResult& sema_;
    std::uint32_t container_;
    std::uint32_t candidate_;
    OtherCallOk otherCallOk_;
    const DeclaredBindingScan* declared_ = nullptr;
    bool containerReadOk_ = false;
};

// Shape-only finder for the scalar loop-region admission: identical in
// shape to `findRegionCandidate` (the scalar gate is the element-type
// check at admission), keyed by binding identity for the same reason --
// sibling loops may each declare their own `const word`.
std::optional<Candidate> findScalarLoopCandidate(const BlockStatement& block,
                                                 std::size_t index,
                                                 const SemaResult& sema,
                                                 int depth) {
    return findRegionCandidate(block, index, sema, depth);
}

// Whole-unit + loop-body proof for a scalar loop candidate: the
// container facts of the header note (fresh literal, declared once,
// never plain-written, never escaped -- mutator pushes allowed), the
// outlive check of `regionFactsSafe`, the loop-body scan above, and the
// other-call reliance condition: when the scan admitted an
// other-receiver call, every read of the container binding unit-wide
// must lie in the container's declaring frame (`containerRange`, from
// BindingUseScan), so no nested frame captured the container, and the
// container must not be mentioned in any parameter default (defaults
// evaluate at call time in the enclosing scope, so the frame range
// alone would miss that capture).
bool scalarLoopFactsSafe(const Candidate& c, const Facts& facts,
                         const SemaResult& sema,
                         const BlockStatement& loopBody,
                         const ScalarLoopBorrowScan::OtherCallOk& otherCallOk,
                         const FrameRange* containerRange,
                         bool containerInParamDefault,
                         const DeclaredBindingScan* declared = nullptr) {
    const auto arrDecl = facts.decls.find(c.arr);
    if (arrDecl == facts.decls.end() || arrDecl->second != 1) return false;
    if (facts.freshArray.count(c.arr) == 0) return false;
    if (facts.escaped.count(c.arr) != 0) return false;
    if (facts.written.count(c.arr) != 0) return false;
    if (facts.globals.count(c.arr) == 0) {
        const auto arrFrame = facts.declFrame.find(c.arr);
        if (arrFrame == facts.declFrame.end() ||
            arrFrame->second != c.depth) {
            return false;
        }
    }
    const auto containerBinding =
        sema.resolvedBindings.find(c.ix->object->nodeId);
    if (containerBinding == sema.resolvedBindings.end()) {
        return false;
    }
    ScalarLoopBorrowScan scan(sema, containerBinding->second, c.d->nodeId,
                              otherCallOk, declared);
    scan.walk(loopBody);
    if (!scan.ok) return false;
    if (scan.usedOtherCall_) {
        if (containerInParamDefault) return false;
        const auto arrFrame = facts.declFrame.find(c.arr);
        if (arrFrame == facts.declFrame.end()) return false;
        if (containerRange &&
            (containerRange->min != arrFrame->second ||
             containerRange->max != arrFrame->second)) {
            return false;
        }
    }
    return true;
}

// A field-read candidate (`const child = node.left`): the declarator, the
// member read, the root binding it is rooted at (by identity, from sema's
// resolved bindings), and the frame the block sits in.
struct FieldCandidate {
    const VariableDeclarator* d = nullptr;
    const MemberExpr* m = nullptr;
    std::uint32_t rootBinding = 0;
    int depth = 0;
};

// Shape-only finder for the field-read admission, keyed by binding
// identity like `findRegionCandidate`: a `const` single plain-identifier
// declarator whose initializer is a non-optional member read rooted at a
// plain identifier with a resolved binding distinct from the candidate's.
// The root's frame and the candidate's uses are checked separately
// (BindingUseScan for the candidate; the region scan below for writes);
// no name-based fact is consulted, so shadowing and repeated names in
// sibling functions (`node` in a dozen tree helpers) cannot conflate two
// bindings.
std::optional<FieldCandidate> findFieldCandidate(const BlockStatement& block,
                                                 std::size_t index,
                                                 const SemaResult& sema,
                                                 int depth) {
    const Stmt* stmt = block.body[index].get();
    if (!stmt || stmt->kind != NodeKind::VariableDeclaration) {
        return std::nullopt;
    }
    const auto& vd = static_cast<const VariableDeclaration&>(*stmt);
    if (vd.kind != VarKind::Const || vd.declarations.size() != 1) {
        return std::nullopt;
    }
    const auto& d = vd.declarations.front();
    if (!d || !d->id || d->id->kind != NodeKind::Identifier || !d->init ||
        d->init->kind != NodeKind::MemberExpr) {
        return std::nullopt;
    }
    const auto& m = static_cast<const MemberExpr&>(*d->init);
    if (m.optional || !m.object ||
        m.object->kind != NodeKind::Identifier) {
        return std::nullopt;
    }
    const auto rootBinding = sema.resolvedBindings.find(m.object->nodeId);
    if (rootBinding == sema.resolvedBindings.end() ||
        rootBinding->second == d->nodeId) {
        return std::nullopt;
    }
    FieldCandidate c;
    c.d = d.get();
    c.m = &m;
    c.rootBinding = rootBinding->second;
    c.depth = depth;
    return c;
}

// The region scan for the field-read admission (the field counterpart of
// RegionBorrowScan above, generalized from "writes rooted at the
// container" to the field's guarded write targets): walks the statements
// after the declarator in its enclosing block and rejects on anything
// that could reseat the root binding, write the borrowed field slot,
// alias-write the root pointee, call unknown code that could reach either
// through an alias, or suspend while the reference is live. Binding
// identity (not names) decides every check.
//
// Admitted writes, deliberately narrow:
//   * a depth-1 write rooted at the candidate to a field other than the
//     borrowed one (`child.key = ...`, `arr[i] = ...`) — the candidate
//     copy and the reference point at the same pointee/storage, so the
//     mutation is identical either way (a same-named field is rejected:
//     through a self-referential cycle it could be the borrowed slot
//     itself, and deeper candidate-rooted paths are rejected outright);
//   * a depth-1 write rooted at the root to another field
//     (`node.height = ...`) — it cannot reseat the borrowed slot.
// Plain writes to third bindings are admitted only as copy-outs: the
// target must be a let/const local declared after the candidate in
// the candidate's frame (pre-existing bindings — locals, parameters,
// globals — may sole-own the root pointee chain, so writing one in
// the region rejects). Any `as`/`!` in the region rejects: the walk
// does not descend into those operands, so a write hidden there
// would evade every check below. Every member access (read or write)
// is checked against the receiver class model: accessors run user
// code (a getter read reseats, a setter write reseats), so any
// access resolving to a get/set accessor rejects — all accessors,
// no purity exception. Every other rooted write — third-party roots
// that may alias the root pointee, deeper paths through either
// binding, `this`-rooted writes — rejects.
class FieldRegionBorrowScan final : public detail::StructuralWalk {
public:
    FieldRegionBorrowScan(const SemaResult& sema, std::uint32_t root,
                          std::uint32_t candidate, std::string field,
                          bool candidateIsArray,
                          const DeclaredBindingScan& declaredFacts,
                          int candidateDepth)
        : sema_(sema),
          root_(root),
          candidate_(candidate),
          field_(std::move(field)),
          candidateIsArray_(candidateIsArray),
          declaredFacts_(declaredFacts),
          candidateDepth_(candidateDepth) {}

    bool ok = true;

protected:
    std::optional<std::uint32_t> bindingOf(const Identifier& id) const {
        const auto it = sema_.resolvedBindings.find(id.nodeId);
        return it == sema_.resolvedBindings.end()
                   ? std::nullopt
                   : std::optional<std::uint32_t>(it->second);
    }

    bool reject() {
        ok = false;
        return true;  // true stops the whole walk
    }

    // Mirrors RegionBorrowScan's allowlist: only non-callback mutators may
    // run on the candidate binding itself.
    static bool allowedCandidateMethod(const std::string& property) {
        static const std::unordered_set<std::string> kAllowed = {
            "push", "pop", "shift", "unshift", "splice", "fill", "reverse",
            "copyWithin"};
        return kAllowed.count(property) != 0;
    }

    // A plain write to a third binding: admitted only for a copy-out
    // local declared after the candidate in the candidate's frame.
    // Declarator node ids are preorder (parser assignment), so an id
    // below the candidate's was declared before it — every parameter
    // of an enclosing frame, every earlier local and every global in
    // scope here — and such a binding may sole-own the root pointee
    // chain, so reseating it in the region rejects. Unknown bindings
    // (imports, function names, for-header bindings whose kind was
    // not recorded) and `var` declarators (hoisted; a write through
    // the hoisted binding can predate the candidate) reject as well.
    bool plainWriteOk(const Identifier& id) {
        const auto binding = bindingOf(id);
        if (!binding) return false;
        if (*binding == root_ || *binding == candidate_) return false;
        if (*binding < candidate_) return false;
        if (declaredFacts_.parameters.count(*binding) != 0) return false;
        const auto kind = declaredFacts_.declaratorKinds.find(*binding);
        if (kind == declaredFacts_.declaratorKinds.end() ||
            kind->second == VarKind::Var) {
            return false;
        }
        const auto frame =
            declaredFacts_.declaratorFrames.find(*binding);
        return frame != declaredFacts_.declaratorFrames.end() &&
               frame->second == candidateDepth_;
    }

    // The receiver type of a member access, from sema's per-node
    // types first and the binding's symbol type second. Unknown and
    // error types yield nothing (the caller then rejects).
    std::optional<Type> receiverType(const Expr& object) const {
        if (const Type* t = sema_.typeOf(object.nodeId);
            t != nullptr && !t->isUnknown() && !t->isError()) {
            return *t;
        }
        if (object.kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(object);
            if (const auto b = bindingOf(id)) {
                const auto it = sema_.symbols.find(*b);
                if (it != sema_.symbols.end() && !it->second.type.isUnknown() &&
                    !it->second.type.isError()) {
                    return it->second.type;
                }
            }
        }
        return std::nullopt;
    }

    // Does `property` resolve to a get/set accessor on class `name`
    // (same-unit declarations first, then the cross-unit registry)?
    // Any accessor rejects: no purity check is attempted.
    bool resolvesToAccessor(const std::string& name,
                            const std::string& property) const {
        std::string current = name;
        bool unknownBase = false;
        for (int guard = 0; guard < 64 && !current.empty(); ++guard) {
            const auto it = declaredFacts_.classAccessors.find(current);
            if (it != declaredFacts_.classAccessors.end()) {
                if (it->second.count(property) != 0) return true;
                const auto base = declaredFacts_.classBase.find(current);
                current = base != declaredFacts_.classBase.end()
                              ? base->second
                              : std::string();
                continue;
            }
            // A same-unit class whose base chain leaves this unit:
            // the inherited member could be an accessor declared on
            // the external base, invisible here and (before model
            // collection) in the registry.
            unknownBase = guard > 0;
            break;
        }
        const ClassModel* model =
            ModelRegistry::get().classByName(name);
        if (model != nullptr) {
            return findClassAccessor(*model, property, /*getter=*/true) !=
                       nullptr ||
                   findClassAccessor(*model, property, /*getter=*/false) !=
                       nullptr;
        }
        return unknownBase;
    }

    // Is `name` a class this unit declares (or the registry knows)?
    // A class-model receiver with neither a same-unit declaration
    // nor a registered model cannot be accessor-checked, so its
    // member accesses reject fail-closed.
    bool classKnown(const std::string& name) const {
        return declaredFacts_.classAccessors.count(name) != 0 ||
               ModelRegistry::get().classByName(name) != nullptr;
    }

    // One member access (read or write) in the region: admitted only
    // when the receiver type resolves and the property is no
    // accessor on its class. Non-class receivers (arrays, strings,
    // structural objects) dispatch no user accessors. Unknown,
    // error and ambient receivers reject — their member could be a
    // getter/setter this scan cannot see.
    bool memberAccessOk(const MemberExpr& m) const {
        if (!m.object) return false;
        // Static access through the class name itself.
        if (m.object->kind == NodeKind::Identifier &&
            resolvesToAccessor(
                static_cast<const Identifier&>(*m.object).name,
                m.property)) {
            return false;
        }
        const std::optional<Type> rt = receiverType(*m.object);
        if (!rt) return false;
        if (rt->kind == TypeKind::Object && rt->name == "$ambient") {
            return false;
        }
        const Type stripped = stripNullish(*rt);
        if (stripped.kind != TypeKind::Class) return true;
        if (!classKnown(stripped.name)) return false;
        return !resolvesToAccessor(stripped.name, m.property);
    }

    // One step of a write-target path, root-outward.
    struct Step {
        bool isMember = false;
        std::string property;  // member steps only
        bool optional = false;
    };

    // A member/index write target rooted at a tracked binding: at most
    // one step (see the class comment). An index step at the root
    // (`node["left"]`, `node[i]`) rejects like a same-field member step.
    bool pathOk(const Expr& target) {
        std::vector<Step> steps;
        const Expr* cur = &target;
        while (cur != nullptr &&
               (cur->kind == NodeKind::MemberExpr ||
                cur->kind == NodeKind::IndexExpr)) {
            Step step;
            if (cur->kind == NodeKind::MemberExpr) {
                const auto& m = static_cast<const MemberExpr&>(*cur);
                step.isMember = true;
                step.property = m.property;
                step.optional = m.optional;
                steps.push_back(std::move(step));
                cur = m.object.get();
            } else {
                const auto& ix = static_cast<const IndexExpr&>(*cur);
                step.optional = ix.optional;
                steps.push_back(std::move(step));
                cur = ix.object.get();
            }
        }
        if (cur == nullptr || cur->kind != NodeKind::Identifier ||
            steps.size() != 1) {
            return false;
        }
        const Step& step = steps.front();
        if (step.optional) return false;
        if (const auto binding =
                bindingOf(static_cast<const Identifier&>(*cur));
            !binding) {
            return false;
        } else if (*binding == candidate_) {
            return !step.isMember || step.property != field_;
        } else if (*binding == root_) {
            return step.isMember && step.property != field_;
        }
        return false;
    }

    // A write target of any admitted form: plain identifiers are judged
    // by writeIdentifier, member/index paths by pathOk, and binding
    // patterns leaf by leaf (a destructured member target writes through
    // the same paths). Anything else fails closed.
    bool targetOk(const Node& target) {
        switch (target.kind) {
            case NodeKind::Identifier:
                return plainWriteOk(
                    static_cast<const Identifier&>(target));
            case NodeKind::MemberExpr:
            case NodeKind::IndexExpr:
                return pathOk(static_cast<const Expr&>(target));
            case NodeKind::ArrayPattern: {
                const auto& ap = static_cast<const ArrayPattern&>(target);
                for (const auto& el : ap.elements) {
                    if (el && !targetOk(*el)) return false;
                }
                return !ap.rest || targetOk(*ap.rest);
            }
            case NodeKind::ObjectPattern: {
                const auto& op = static_cast<const ObjectPattern&>(target);
                for (const auto& prop : op.properties) {
                    if (prop && prop->value && !targetOk(*prop->value)) {
                        return false;
                    }
                }
                return !op.rest || targetOk(*op.rest);
            }
            case NodeKind::AssignmentPattern: {
                const auto& ap = static_cast<const AssignmentPattern&>(target);
                return ap.left != nullptr && targetOk(*ap.left);
            }
            case NodeKind::RestElement: {
                const auto& re = static_cast<const RestElement&>(target);
                return re.argument != nullptr && targetOk(*re.argument);
            }
            default:
                return false;
        }
    }

    bool onNode(const Node& node) override {
        if (!ok) return true;
        switch (node.kind) {
            case NodeKind::AsExpr:
            case NodeKind::NonNullExpr:
                // The walk never descends into these operands, so any
                // write/call/capture inside `(...) as T` / `(...)!`
                // would evade every check in this scan. Reject the
                // wrapper itself (the lane-3 wholesale rejection).
                return reject();
            case NodeKind::MemberExpr: {
                // Every member access in the region counts — reads
                // and writes, on the root, the candidate and third
                // objects alike: a getter read or a setter write
                // runs user code that can reseat the borrowed slot.
                const auto& m = static_cast<const MemberExpr&>(node);
                if (!memberAccessOk(m)) return reject();
                return false;
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(node);
                if (!c.optional && c.callee &&
                    c.callee->kind == NodeKind::MemberExpr) {
                    const auto& m =
                        static_cast<const MemberExpr&>(*c.callee);
                    if (!m.optional && m.object &&
                        m.object->kind == NodeKind::Identifier &&
                        bindingOf(static_cast<const Identifier&>(*m.object)) ==
                            candidate_ &&
                        // Only a builtin Array receiver: a user class
                        // with a same-named method would run its own
                        // code (and could reseat through a self-cycle)
                        // under this name-only allowance.
                        candidateIsArray_ &&
                        allowedCandidateMethod(m.property)) {
                        return false;
                    }
                }
                return reject();
            }
            case NodeKind::NewExpr:
            case NodeKind::AwaitExpr:
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
                return reject();
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(node);
                if (!a.target || !targetOk(*a.target)) return reject();
                return false;
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(node);
                if (!u.operand || !targetOk(*u.operand)) return reject();
                return false;
            }
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(node);
                if (u.op == UnaryOp::Delete && u.operand &&
                    !targetOk(*u.operand)) {
                    return reject();
                }
                return false;
            }
            case NodeKind::ForOfStatement: {
                const auto& f = static_cast<const ForOfStatement&>(node);
                if (f.isAwait) return reject();
                if (f.left && f.left->kind != NodeKind::VariableDeclaration &&
                    !targetOk(*f.left)) {
                    return reject();
                }
                return false;
            }
            case NodeKind::ForInStatement: {
                const auto& f = static_cast<const ForInStatement&>(node);
                if (f.left && f.left->kind != NodeKind::VariableDeclaration &&
                    !targetOk(*f.left)) {
                    return reject();
                }
                return false;
            }
            default:
                return false;
        }
    }

    void writeIdentifier(const Identifier& id) override {
        if (!plainWriteOk(id)) {
            ok = false;
        }
    }

private:
    const SemaResult& sema_;
    std::uint32_t root_;
    std::uint32_t candidate_;
    std::string field_;
    bool candidateIsArray_;
    const DeclaredBindingScan& declaredFacts_;
    int candidateDepth_;
};

// Region-local proof for a field candidate: the scan above finds no
// disqualifying construct after the declarator in its enclosing block.
bool fieldRegionFactsSafe(const FieldCandidate& c, const SemaResult& sema,
                          const BlockStatement& block, std::size_t index,
                          bool candidateIsArray,
                          const DeclaredBindingScan& declaredFacts) {
    FieldRegionBorrowScan scan(sema, c.rootBinding, c.d->nodeId,
                               c.m->property, candidateIsArray,
                               declaredFacts, c.depth);
    for (std::size_t i = index + 1; i < block.body.size(); ++i) {
        if (block.body[i]) scan.walk(*block.body[i]);
        if (!scan.ok) return false;
    }
    return scan.ok;
}

// An identifier-alias candidate (`const n = node`): the declarator, the
// source identifier read, its resolved binding (by identity), and the
// frame the block sits in.
struct IdentCandidate {
    const VariableDeclarator* d = nullptr;
    const Identifier* source = nullptr;
    std::uint32_t sourceBinding = 0;
    int depth = 0;
};

// Shape-only finder for the identifier-alias admission, keyed by binding
// identity like `findFieldCandidate`. A same-named source is rejected:
// the emitted initializer would spell the candidate's own name, which
// in C++ denotes the binding being declared inside its initializer.
std::optional<IdentCandidate> findIdentCandidate(const BlockStatement& block,
                                                 std::size_t index,
                                                 const SemaResult& sema,
                                                 int depth) {
    const Stmt* stmt = block.body[index].get();
    if (!stmt || stmt->kind != NodeKind::VariableDeclaration) {
        return std::nullopt;
    }
    const auto& vd = static_cast<const VariableDeclaration&>(*stmt);
    if (vd.kind != VarKind::Const || vd.declarations.size() != 1) {
        return std::nullopt;
    }
    const auto& d = vd.declarations.front();
    if (!d || !d->id || d->id->kind != NodeKind::Identifier || !d->init ||
        d->init->kind != NodeKind::Identifier) {
        return std::nullopt;
    }
    const auto& src = static_cast<const Identifier&>(*d->init);
    if (src.name ==
        static_cast<const Identifier&>(*d->id).name) {
        return std::nullopt;
    }
    const auto srcBinding = sema.resolvedBindings.find(src.nodeId);
    if (srcBinding == sema.resolvedBindings.end() ||
        srcBinding->second == d->nodeId) {
        return std::nullopt;
    }
    IdentCandidate c;
    c.d = d.get();
    c.source = &src;
    c.sourceBinding = srcBinding->second;
    c.depth = depth;
    return c;
}

// The region scan for the identifier-alias admission: walks the
// statements after the declarator in its enclosing block. Unlike the
// field lane, ordinary calls are admitted (see the header note): the
// only divergence a call could introduce is reseating the source slot,
// which needs the slot itself — passed as a direct argument to a
// potentially-`ref` callee, captured by a closure created here, or
// reachable while suspended at an `await` — and each of those rejects.
// Plain writes to the source or candidate reject (the walk reports
// plain identifier targets, update operands and pattern leaves through
// writeIdentifier); writes rooted at them (field/element stores into
// the shared pointee/storage) are admitted at any depth. `delete` of a
// plain source/candidate operand rejects explicitly (the walk reports
// the operand as a read).
class IdentRegionBorrowScan final : public detail::StructuralWalk {
public:
    IdentRegionBorrowScan(const SemaResult& sema, std::uint32_t source,
                          std::uint32_t candidate)
        : sema_(sema), source_(source), candidate_(candidate) {}

    bool ok = true;

protected:
    std::optional<std::uint32_t> bindingOf(const Identifier& id) const {
        const auto it = sema_.resolvedBindings.find(id.nodeId);
        return it == sema_.resolvedBindings.end()
                   ? std::nullopt
                   : std::optional<std::uint32_t>(it->second);
    }

    bool reject() {
        ok = false;
        return true;  // true stops the whole walk
    }

    // A direct argument spelling the source slot itself (or a spread of
    // it): a `ref` callee could reseat the slot through it.
    bool sourceArg(const Expr* e) const {
        if (e == nullptr) return false;
        if (e->kind == NodeKind::SpreadElement) {
            return sourceArg(
                static_cast<const SpreadElement&>(*e).argument.get());
        }
        return e->kind == NodeKind::Identifier &&
               bindingOf(static_cast<const Identifier&>(*e)) == source_;
    }

    bool anySourceArg(const ExprList& args) const {
        for (const auto& a : args) {
            if (sourceArg(a.get())) return true;
        }
        return false;
    }

    bool onNode(const Node& node) override {
        if (!ok) return true;
        switch (node.kind) {
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(node);
                if (anySourceArg(c.arguments)) return reject();
                return false;
            }
            case NodeKind::NewExpr: {
                const auto& n = static_cast<const NewExpr&>(node);
                if (anySourceArg(n.arguments)) return reject();
                return false;
            }
            case NodeKind::AwaitExpr:
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
                return reject();
            case NodeKind::ForOfStatement: {
                const auto& f = static_cast<const ForOfStatement&>(node);
                if (f.isAwait) return reject();
                return false;
            }
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(node);
                if (u.op == UnaryOp::Delete && u.operand &&
                    u.operand->kind == NodeKind::Identifier) {
                    const auto b =
                        bindingOf(static_cast<const Identifier&>(*u.operand));
                    if (b && (*b == source_ || *b == candidate_)) {
                        return reject();
                    }
                }
                return false;
            }
            default:
                return false;
        }
    }

    void writeIdentifier(const Identifier& id) override {
        const auto binding = bindingOf(id);
        if (binding && (*binding == source_ || *binding == candidate_)) {
            ok = false;
        }
    }

private:
    const SemaResult& sema_;
    std::uint32_t source_;
    std::uint32_t candidate_;
};

// Region-local proof for an identifier candidate: the scan above finds
// no disqualifying construct after the declarator in its enclosing
// block.
bool identRegionFactsSafe(const IdentCandidate& c, const SemaResult& sema,
                          const BlockStatement& block, std::size_t index) {
    IdentRegionBorrowScan scan(sema, c.sourceBinding, c.d->nodeId);
    for (std::size_t i = index + 1; i < block.body.size(); ++i) {
        if (block.body[i]) scan.walk(*block.body[i]);
        if (!scan.ok) return false;
    }
    return scan.ok;
}

// Seeks any mention (read or write) of the given bindings in one
// parameter default expression. The wrappers the structural walk does
// not descend into (`as`, `!`, class bodies) fail closed.
class BindingMentionScan final : public detail::StructuralWalk {
public:
    BindingMentionScan(const SemaResult& sema,
                       std::unordered_set<std::uint32_t> seek)
        : sema_(sema), seek_(std::move(seek)) {}

    bool found = false;

protected:
    bool onNode(const Node& n) override {
        if (found) return true;
        if (n.kind == NodeKind::AsExpr || n.kind == NodeKind::NonNullExpr ||
            n.kind == NodeKind::ClassDeclaration) {
            found = true;
            return true;
        }
        return false;
    }

    void check(const Identifier& id) {
        const auto it = sema_.resolvedBindings.find(id.nodeId);
        if (it != sema_.resolvedBindings.end() &&
            seek_.count(it->second) != 0) {
            found = true;
        }
    }

    void readIdentifier(const Identifier& id) override { check(id); }
    void writeIdentifier(const Identifier& id) override { check(id); }

private:
    const SemaResult& sema_;
    std::unordered_set<std::uint32_t> seek_;
};

// A by-value array parameter owns its storage for the call. In a numeric
// loop, borrowing a class handle slot is safe when the remaining statements
// cannot replace any array element or invoke user code. In particular a
// direct numeric field assignment changes the same object under either
// spelling. Reject everything outside this small arithmetic grammar.
class NumericRecordScan final : public detail::StructuralWalk {
public:
    using Predicate = std::function<bool(const Expr&)>;
    NumericRecordScan(Predicate numeric, Predicate record, Predicate math)
        : numeric_(std::move(numeric)), record_(std::move(record)),
          math_(std::move(math)) {}

    bool safe() const { return !stopped(); }

private:
    Predicate numeric_, record_, math_;

    bool onNode(const Node& node) override {
        switch (node.kind) {
            case NodeKind::BlockStatement:
            case NodeKind::WhileStatement:
            case NodeKind::expressionstatement:
            case NodeKind::Identifier:
            case NodeKind::NumberLiteral:
            case NodeKind::BinaryExpr:
                return false;
            case NodeKind::VariableDeclaration: {
                const auto& decl = static_cast<const VariableDeclaration&>(node);
                for (const auto& d : decl.declarations) {
                    if (!d || !d->id || d->id->kind != NodeKind::Identifier ||
                        !d->init) return true;
                }
                return false;
            }
            case NodeKind::IndexExpr: {
                const auto& ix = static_cast<const IndexExpr&>(node);
                return ix.optional || !ix.object || !ix.index ||
                       ix.object->kind != NodeKind::Identifier ||
                       !record_(ix) || !numeric_(*ix.index);
            }
            case NodeKind::MemberExpr: {
                const auto& m = static_cast<const MemberExpr&>(node);
                if (m.optional || !m.object ||
                    m.object->kind != NodeKind::Identifier) return true;
                return !math_(*m.object) && (!record_(*m.object) || !numeric_(m));
            }
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(node);
                if (call.optional || !call.callee ||
                    call.callee->kind != NodeKind::MemberExpr) return true;
                const auto& m = static_cast<const MemberExpr&>(*call.callee);
                return !m.object || !math_(*m.object);
            }
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(node);
                return !a.target || (a.target->kind != NodeKind::Identifier &&
                       a.target->kind != NodeKind::MemberExpr) || !numeric_(*a.target);
            }
            default:
                return true;
        }
    }
};

}  // namespace

void Generator::analyzeArrayRefs(const Program& program) {
    arrayRefDecls_.clear();
    Facts facts;
    for (const auto& stmt : program.body) {
        if (stmt) scanStmt(*stmt, facts);
    }
    // Complete-or-nothing for the general array lanes: a construct the walk does
    // not model may mutate or alias any array, so no array candidate is
    // safe under the name-based proof. The numeric parameter, field-read
    // and identifier-alias lanes below are
    // region-local and keyed by binding identity (their own scans walk
    // the whole program), so they run regardless; blocks the walk never
    // reached (class bodies) simply yield no candidates there.
    const bool complete = facts.complete;

    auto arrayType = [this, &facts](const Candidate& c) {
        Type type = effectiveType(*c.ix->object);
        if (type.kind == TypeKind::Array) return type;
        const auto site = facts.declSites.find(c.arr);
        if (site == facts.declSites.end() || site->second == nullptr) {
            return type;
        }
        if (const auto declared = resolvedBindingType(*site->second)) {
            return *declared;
        }
        return type;
    };

    // A declared type on the candidate binding must be exactly the element
    // type (sema type equality, not merely an assignable wider type such as
    // `string | undefined`): only then does the declared annotation spell
    // identically in C++ to the element the reference binds. The annotation's
    // own type (`typeOfNode`, sema-published first) is the source; the
    // resolved binding type is only the fallback when the annotation node
    // has no published/mapped type. An unannotated binding is unaffected.
    auto declaredTypeExact = [this](const Candidate& c, const Type& elem) {
        if (!c.d->type) return true;
        std::optional<Type> announced = typeOfNode(*c.d->type);
        if (!announced) announced = resolvedBindingType(*c.d);
        if (!announced || announced->isUnknown() || announced->isError()) {
            return false;
        }
        return *announced == elem;
    };

    // Namespace-scope `const` globals and the exported subset, by
    // binding identity: the identifier-alias lane's lifetime rule
    // admits a same-frame source or a const global (see the header
    // note), and an exported global is excluded because another module
    // shares its slot. Declarator node ids are the binding ids
    // `resolvedBindings` maps uses to.
    std::unordered_set<std::uint32_t> constGlobals;
    std::unordered_set<std::uint32_t> exportedBindings;
    {
        std::unordered_map<std::string, std::uint32_t> topByName;
        const auto noteVarDecl = [&](const VariableDeclaration& vd,
                                     bool exported) {
            for (const auto& d : vd.declarations) {
                if (!d) continue;
                if (vd.kind == VarKind::Const) {
                    constGlobals.insert(d->nodeId);
                }
                if (exported) exportedBindings.insert(d->nodeId);
                if (d->id && d->id->kind == NodeKind::Identifier) {
                    topByName.emplace(
                        static_cast<const Identifier&>(*d->id).name,
                        d->nodeId);
                }
            }
        };
        for (const auto& stmtPtr : program.body) {
            if (!stmtPtr) continue;
            if (stmtPtr->kind == NodeKind::VariableDeclaration) {
                noteVarDecl(
                    static_cast<const VariableDeclaration&>(*stmtPtr),
                    false);
            } else if (stmtPtr->kind == NodeKind::ExportDeclaration) {
                const auto& ed =
                    static_cast<const ExportDeclaration&>(*stmtPtr);
                if (ed.declaration &&
                    ed.declaration->kind == NodeKind::VariableDeclaration) {
                    noteVarDecl(
                        static_cast<const VariableDeclaration&>(
                            *ed.declaration),
                        true);
                }
            }
        }
        for (const auto& stmtPtr : program.body) {
            if (!stmtPtr || stmtPtr->kind != NodeKind::ExportDeclaration) {
                continue;
            }
            const auto& ed = static_cast<const ExportDeclaration&>(*stmtPtr);
            for (const auto& spec : ed.specifiers) {
                if (!spec || spec->local.empty()) continue;
                const auto it = topByName.find(spec->local);
                if (it != topByName.end()) {
                    exportedBindings.insert(it->second);
                }
            }
            if (ed.defaultExpr &&
                ed.defaultExpr->kind == NodeKind::Identifier) {
                const auto& id =
                    static_cast<const Identifier&>(*ed.defaultExpr);
                const auto it = topByName.find(id.name);
                if (it != topByName.end()) {
                    exportedBindings.insert(it->second);
                }
            }
        }
    }

    // Region-path use facts, keyed by binding identity (see
    // findRegionCandidate): collect the shape-qualified candidate
    // bindings, then record their plain writes and read frame ranges in
    // one walk. Identifier-alias candidates track the source binding
    // alongside the candidate, so the source's plain writes, read
    // frame range, declaration frame and ref-parameter mark land in
    // the same walk.
    std::unordered_set<std::uint32_t> regionTracked;
    for (std::size_t b = 0; b < facts.blocks.size(); ++b) {
        const BlockStatement* block = facts.blocks[b];
        for (std::size_t i = 0; i < block->body.size(); ++i) {
            if (const auto cand = findRegionCandidate(
                    *block, i, sema_, facts.blockFrames[b])) {
                regionTracked.insert(cand->d->nodeId);
            }
            if (const auto cand = findFieldCandidate(
                    *block, i, sema_, facts.blockFrames[b])) {
                regionTracked.insert(cand->d->nodeId);
                // Track the root too: the field lane's cell proxy
                // (written plainly or through a rooted path, yet read
                // from a nested frame) is computed from the same
                // BindingUseScan facts keyed by binding identity.
                regionTracked.insert(cand->rootBinding);
            }
            if (const auto cand = findIdentCandidate(
                    *block, i, sema_, facts.blockFrames[b])) {
                regionTracked.insert(cand->d->nodeId);
                regionTracked.insert(cand->sourceBinding);
            }
            // Scalar loop candidates: track the candidate (plain writes
            // and read frames) and its container (read frames, for the
            // other-call reliance condition in scalarLoopFactsSafe).
            if (facts.blockLoopBody[b] != nullptr) {
                if (const auto cand = findScalarLoopCandidate(
                        *block, i, sema_, facts.blockFrames[b])) {
                    regionTracked.insert(cand->d->nodeId);
                    const auto cont = sema_.resolvedBindings.find(
                        cand->ix->object->nodeId);
                    if (cont != sema_.resolvedBindings.end()) {
                        regionTracked.insert(cont->second);
                    }
                }
            }
        }
    }
    // Track the fresh-literal bindings in the same walk: a binding
    // plain-written anywhere keeps its storage from being proven fresh
    // for RegionBorrowScan (see below).
    for (const auto& entry : facts.freshArrayBindings) {
        regionTracked.insert(entry.first);
    }
    BindingUseScan useScan(sema_, regionTracked);
    for (const auto& stmt : program.body) {
        if (stmt) useScan.walk(*stmt);
    }

    // Proven-fresh receiver bindings for RegionBorrowScan's widened
    // call admission: array-literal declarators (binding-keyed in
    // `facts.freshArrayBindings`) never plain-written in the unit. The
    // binding-keyed pass above covers assignments, updates and pattern
    // writes; the name-keyed `facts.written` additionally catches
    // for-of/in targets, which StructuralWalk visits as identifier
    // reads — rejecting a same-named binding written in another scope
    // is the fail-closed price of that net.
    std::unordered_set<std::uint32_t> provenFreshArrays;
    for (const auto& entry : facts.freshArrayBindings) {
        if (useScan.writtenPlain.count(entry.first) != 0) continue;
        const VariableDeclarator* d = entry.second;
        if (!d || !d->id || d->id->kind != NodeKind::Identifier) continue;
        if (facts.written.count(
                static_cast<const Identifier&>(*d->id).name) != 0) {
            continue;
        }
        provenFreshArrays.insert(entry.first);
    }

    // Scalar loop lane support (see ScalarLoopBorrowScan): the
    // declarator bindings declared in this unit, each block's frame by
    // pointer, and the other-receiver call predicate. A receiver
    // qualifies only as a declarator-bound std `Map`/`Set` (declared
    // type plus a non-callback collection method) or as a
    // proven-fresh array binding (the set built above, mirroring
    // RegionBorrowScan's widening) with a non-callback array method.
    // Distinctness from the container and candidate is enforced by the
    // scan itself before this predicate is consulted.
    DeclaredBindingScan declaredScan;
    for (const auto& stmt : program.body) {
        if (stmt) declaredScan.walk(*stmt);
    }
    std::unordered_map<const BlockStatement*, int> blockFrameByPtr;
    for (std::size_t b = 0; b < facts.blocks.size(); ++b) {
        blockFrameByPtr[facts.blocks[b]] = facts.blockFrames[b];
    }
    // A Map/Set receiver qualifies only when its declarator literally
    // constructs the builtin (`new Map(...)` / `new Set(...)`: no
    // same-unit user class of that name, no same-unit declarator
    // binding shadowing the callee) and the binding is never
    // plain-written (no reseat to a subclass instance). The declared
    // type name alone would trust a subclass override whose methods
    // live in class bodies this walk cannot see.
    auto builtinConstructed = [this, &declaredScan, &useScan](
                                  std::uint32_t binding, const char* want) {
        if (useScan.writtenPlain.count(binding) != 0) return false;
        if (declaredScan.classBase.count(want) != 0 ||
            declaredScan.classAccessors.count(want) != 0) {
            return false;
        }
        const auto initIt = declaredScan.declaratorInits.find(binding);
        if (initIt == declaredScan.declaratorInits.end() ||
            initIt->second == nullptr ||
            initIt->second->kind != NodeKind::NewExpr) {
            return false;
        }
        const auto& construction =
            static_cast<const NewExpr&>(*initIt->second);
        if (!construction.callee ||
            construction.callee->kind != NodeKind::Identifier) {
            return false;
        }
        const auto& callee =
            static_cast<const Identifier&>(*construction.callee);
        if (callee.name != want) return false;
        const auto calleeBinding = sema_.resolvedBindings.find(callee.nodeId);
        if (calleeBinding != sema_.resolvedBindings.end() &&
            declaredScan.declared.count(calleeBinding->second) != 0) {
            return false;
        }
        return true;
    };
    auto otherCallOk = [this, &declaredScan, &provenFreshArrays,
                        &builtinConstructed](const Identifier& receiver,
                                             const std::string& property) {
        const auto bindingIt = sema_.resolvedBindings.find(receiver.nodeId);
        if (bindingIt == sema_.resolvedBindings.end()) return false;
        const std::uint32_t binding = bindingIt->second;
        const Type rt = effectiveType(receiver);
        if (rt.kind == TypeKind::Class && rt.name == "Map" &&
            rt.parts.size() >= 2 &&
            declaredScan.declared.count(binding) != 0 &&
            builtinConstructed(binding, "Map")) {
            static const std::unordered_set<std::string> kMapMethods = {
                "get", "has", "set", "delete", "clear", "keys", "values",
                "entries"};
            if (kMapMethods.count(property) != 0) return true;
        }
        if (rt.kind == TypeKind::Class && rt.name == "Set" &&
            !rt.parts.empty() &&
            declaredScan.declared.count(binding) != 0 &&
            builtinConstructed(binding, "Set")) {
            static const std::unordered_set<std::string> kSetMethods = {
                "add", "has", "delete", "clear", "keys", "values",
                "entries", "union", "intersection", "difference",
                "isSubsetOf", "isSupersetOf", "isDisjointFrom",
                "symmetricDifference"};
            if (kSetMethods.count(property) != 0) return true;
        }
        if (provenFreshArrays.count(binding) != 0) {
            static const std::unordered_set<std::string> kArrayMethods = {
                "push", "pop", "shift", "unshift", "splice", "fill",
                "reverse", "copyWithin", "includes", "indexOf",
                "lastIndexOf", "at", "binarySearch", "join", "slice",
                "concat", "flat", "toString", "toSorted", "toReversed"};
            // join/toString stringify elements: on a fresh array of
            // objects an element's toString could run user code and
            // shrink the container. Scalar elements only.
            if (property == "join" || property == "toString") {
                if (rt.kind != TypeKind::Array || rt.parts.empty()) {
                    return false;
                }
                const TypeKind ek = rt.parts[0].kind;
                if (ek != TypeKind::F64 && ek != TypeKind::Native &&
                    ek != TypeKind::Boolean && ek != TypeKind::String) {
                    return false;
                }
            }
            return kArrayMethods.count(property) != 0;
        }
        return false;
    };

    // Admitted field-lane declarators and their roots, for the
    // owning-root post-pass below: a root admitted as a reference
    // (arrayRefDecls_) only after its dependent field candidate was
    // considered must still disqualify that candidate.
    std::unordered_map<std::uint32_t, std::uint32_t> fieldRootByDecl;

    // The field lane's owning-root rule: the root binding must own
    // its pointee outright. A root that is itself an admitted
    // reference declarator (index/field lanes), a non-owning or
    // identity-borrowed parameter (escape_analysis's sets), or a
    // cell (a declarator written plainly or through a rooted path
    // yet read from a nested frame — the cell rule of
    // support/core/captures.cpp, recomputed identity-keyed here
    // because capture analysis runs after this pass) may alias a
    // pointee some other binding solely owns.
    auto rootIsCell = [this, &useScan, &declaredScan](std::uint32_t root) {
        if (declaredScan.declared.count(root) == 0) return false;
        const auto frame = useScan.declFrame.find(root);
        if (frame == useScan.declFrame.end()) return false;
        const bool written =
            useScan.writtenPlain.count(root) != 0 ||
            useScan.rootedWritten.count(root) != 0;
        if (!written) return false;
        const auto range = useScan.reads.find(root);
        if (range != useScan.reads.end() &&
            range->second.max > frame->second) {
            return true;
        }
        // A mention in a parameter default is a nested-frame read
        // even though the walk records defaults in the enclosing
        // frame (defaults evaluate at call time in the enclosing
        // scope, but the capturing frame is the callee's).
        const std::unordered_set<std::uint32_t> seek{root};
        for (const Expr* def : useScan.paramDefaults) {
            if (def == nullptr) continue;
            BindingMentionScan mention(sema_, seek);
            mention.walk(*def);
            if (mention.found) return true;
        }
        return false;
    };
    auto rootOwning = [this, &rootIsCell](std::uint32_t root) {
        return arrayRefDecls_.count(root) == 0 &&
               nonOwningParamDecls_.count(root) == 0 &&
               identityBorrowParamDecls_.count(root) == 0 &&
               !rootIsCell(root);
    };

    std::optional<std::uint32_t> mathImport;
    for (const auto& stmt : program.body) {
        if (!stmt || stmt->kind != NodeKind::ImportDeclaration) continue;
        const auto& imp = static_cast<const ImportDeclaration&>(*stmt);
        if (imp.source == "std/math" && imp.defaultBinding == "Math")
            mathImport = imp.nodeId;
    }
    auto numericRecordBorrow = [&](const Candidate& c, const BlockStatement& block,
                                   std::size_t index) {
        const auto binding = sema_.resolvedBindings.find(c.ix->object->nodeId);
        if (binding == sema_.resolvedBindings.end()) return false;
        const auto owner = binding->second;
        const auto frame = useScan.declFrame.find(owner);
        if (!declaredScan.parameters.count(owner) || frame == useScan.declFrame.end() ||
            frame->second != c.depth || useScan.refParams.count(owner) ||
            useScan.sawAsOrNonNull || useScan.writtenPlain.count(owner) ||
            useScan.writtenPlain.count(c.d->nodeId) || !rootOwning(owner)) return false;
        const auto reads = useScan.reads.find(c.d->nodeId);
        if (reads == useScan.reads.end() || reads->second.min != c.depth ||
            reads->second.max != c.depth) return false;
        const Type arr = effectiveType(*c.ix->object);
        if (arr.kind != TypeKind::Array) return false;
        const Type elem = arrayElemOf(arr);
        // Same-unit class models are registered after this analysis.
        // arrayRefDeclText rechecks the counted handle spelling at emission.
        if (elem.kind != TypeKind::Class || !declaredTypeExact(c, elem) ||
            (c.ix->index->kind != NodeKind::Identifier &&
             c.ix->index->kind != NodeKind::NumberLiteral)) return false;
        const auto accessors = declaredScan.classAccessors.find(elem.name);
        if (accessors == declaredScan.classAccessors.end() ||
            !accessors->second.empty() || !declaredScan.classBase.at(elem.name).empty())
            return false;
        NumericRecordScan scan(
            [this](const Expr& e) {
                const Type t = effectiveType(e);
                return t.isNumber() || isNativeInteger(t) || isNativeFloat(t);
            },
            [&](const Expr& e) { return effectiveType(e) == elem; },
            [&](const Expr& e) {
                if (!mathImport || e.kind != NodeKind::Identifier ||
                    static_cast<const Identifier&>(e).name != "Math") return false;
                const auto it = sema_.resolvedBindings.find(e.nodeId);
                return it != sema_.resolvedBindings.end() && it->second == *mathImport;
            });
        for (std::size_t j = index + 1; j < block.body.size() && scan.safe(); ++j) {
            if (block.body[j]) scan.walk(*block.body[j]);
        }
        return scan.safe();
    };

    // Every block the walk saw, with the frame it sits in.
    for (std::size_t b = 0; b < facts.blocks.size(); ++b) {
        const BlockStatement* block = facts.blocks[b];
        for (std::size_t i = 0; i < block->body.size(); ++i) {
            if (facts.blockLoopBody[b]) {
                if (const auto c = findRegionCandidate(*block, i, sema_, facts.blockFrames[b]);
                    c && numericRecordBorrow(*c, *block, i)) {
                    arrayRefDecls_.insert(c->d->nodeId);
                    continue;
                }
            }
            if (complete) {
                if (const auto cand =
                        findCandidate(*block, i, facts, facts.blockFrames[b]);
                    cand && candidateFactsSafe(*cand, facts)) {
                    const Type arrType = arrayType(*cand);
                    if (candidateTypeSafe(arrType) &&
                        declaredTypeExact(*cand, arrayElemOf(arrType))) {
                        arrayRefDecls_.insert(cand->d->nodeId);
                        continue;
                    }
                }
                // Region-scoped admission (handle elements only — nested
                // arrays and counted class handles, `isHandleElement`):
                // the shape above failed on whole-unit facts, but the
                // borrow may still be sound within the enclosing block.
                // Root writes through the binding (push, field writes)
                // mutate the same pointee/storage identically under a
                // copy or a reference and are admitted by the identity
                // facts above; the region scan bounds everything else.
                // See the header note and RegionBorrowScan.
                if (const auto cand = findRegionCandidate(
                        *block, i, sema_, facts.blockFrames[b])) {
                    const Type arrType = arrayType(*cand);
                    CppInfo ec;
                    const std::uint32_t candBinding = cand->d->nodeId;
                    bool framesOk = !useScan.sawAsOrNonNull &&
                                    useScan.writtenPlain.count(candBinding) == 0;
                    if (framesOk) {
                        const auto rangeIt = useScan.reads.find(candBinding);
                        if (rangeIt != useScan.reads.end() &&
                            (rangeIt->second.min != cand->depth ||
                             rangeIt->second.max != cand->depth)) {
                            framesOk = false;
                        }
                    }
                    if (framesOk && arrType.kind == TypeKind::Array &&
                        arrayElementInfo(arrayElemOf(arrType), ec) &&
                        ec.representable && isHandleElement(ec) &&
                        declaredTypeExact(*cand, arrayElemOf(arrType)) &&
                        regionFactsSafe(*cand, facts, sema_, *block, i,
                                        provenFreshArrays,
                                        [this](const std::string& name) {
                                            return hasValueBinding(name);
                                        })) {
                        arrayRefDecls_.insert(cand->d->nodeId);
                    }
                }
                // Scalar loop-region admission (see the header note and
                // ScalarLoopBorrowScan): the shape above failed on
                // whole-unit facts (the container's fill mutates it), but
                // the borrow is sound when the whole innermost loop
                // body is clean. Scalar element only; the candidate must
                // never be plain-written and be read only in its
                // declaring frame, a declared type must be exactly the
                // element type, and the loop body must sit in the
                // candidate's frame.
                if (const auto cand = findScalarLoopCandidate(
                        *block, i, sema_, facts.blockFrames[b])) {
                    const BlockStatement* loopBody =
                        facts.blockLoopBody[b];
                    const Type arrType = arrayType(*cand);
                    CppInfo ec;
                    const std::uint32_t candBinding = cand->d->nodeId;
                    bool framesOk = loopBody != nullptr &&
                                    !useScan.sawAsOrNonNull &&
                                    useScan.writtenPlain.count(candBinding) ==
                                        0;
                    if (framesOk) {
                        const auto rangeIt =
                            useScan.reads.find(candBinding);
                        if (rangeIt != useScan.reads.end() &&
                            (rangeIt->second.min != cand->depth ||
                             rangeIt->second.max != cand->depth)) {
                            framesOk = false;
                        }
                    }
                    if (framesOk) {
                        const auto loopFrame =
                            blockFrameByPtr.find(loopBody);
                        if (loopFrame == blockFrameByPtr.end() ||
                            loopFrame->second != cand->depth) {
                            framesOk = false;
                        }
                    }
                    const FrameRange* containerRange = nullptr;
                    bool containerInParamDefault = false;
                    if (const auto contIt = sema_.resolvedBindings.find(
                            cand->ix->object->nodeId);
                        contIt != sema_.resolvedBindings.end()) {
                        const auto rangeIt =
                            useScan.reads.find(contIt->second);
                        if (rangeIt != useScan.reads.end()) {
                            containerRange = &rangeIt->second;
                        }
                        std::unordered_set<std::uint32_t> seek{
                            contIt->second};
                        for (const Expr* def : useScan.paramDefaults) {
                            if (def == nullptr) continue;
                            BindingMentionScan mention(sema_, seek);
                            mention.walk(*def);
                            if (mention.found) {
                                containerInParamDefault = true;
                                break;
                            }
                        }
                    }
                    if (framesOk && arrType.kind == TypeKind::Array &&
                        arrayElementInfo(arrayElemOf(arrType), ec) &&
                        ec.representable && isScalarElement(ec.shape) &&
                        declaredTypeExact(*cand, arrayElemOf(arrType)) &&
                        scalarLoopFactsSafe(
                            *cand, facts, sema_, *loopBody, otherCallOk,
                            containerRange, containerInParamDefault,
                            &declaredScan)) {
                        arrayRefDecls_.insert(cand->d->nodeId);
                    }
                }
            }
            // Field-read admission (see the header note and
            // FieldRegionBorrowScan): region-local and identity-keyed,
            // so it runs even when the name-based walk is incomplete.
            // The candidate must never be plain-written and read only in
            // its declaring frame (BindingUseScan), its binding shape
            // must be a counted handle or nested array (bare or
            // OptionalHandle-wrapped), a declared type must be exactly
            // the binding type, and the region scan must find no
            // disqualifying construct after the declarator.
            if (const auto cand = findFieldCandidate(
                    *block, i, sema_, facts.blockFrames[b])) {
                const CppInfo ci = bindingCpp(*cand->d);
                const std::uint32_t candBinding = cand->d->nodeId;
                // The BindingUseScan blind spot is load-bearing here:
                // the whole-unit `complete` gate does not cover this
                // lane, so any `as`/`!` in the unit (whose operands
                // the walk never visits) rejects the candidate.
                bool framesOk = !useScan.sawAsOrNonNull &&
                                rootOwning(cand->rootBinding) &&
                                useScan.writtenPlain.count(candBinding) == 0 &&
                                fieldRefShapeOk(ci);
                if (framesOk) {
                    const auto rangeIt = useScan.reads.find(candBinding);
                    if (rangeIt != useScan.reads.end() &&
                        (rangeIt->second.min != cand->depth ||
                         rangeIt->second.max != cand->depth)) {
                        framesOk = false;
                    }
                }
                if (framesOk && cand->d->type) {
                    std::optional<Type> announced = typeOfNode(*cand->d->type);
                    if (!announced) {
                        announced = resolvedBindingType(*cand->d);
                    }
                    if (!announced || announced->isUnknown() ||
                        announced->isError() || *announced != ci.type) {
                        framesOk = false;
                    }
                }
                if (framesOk &&
                    fieldRegionFactsSafe(
                        *cand, sema_, *block, i,
                        ci.shape == Shape::Array, declaredScan)) {
                    arrayRefDecls_.insert(candBinding);
                    fieldRootByDecl.emplace(candBinding, cand->rootBinding);
                }
            }
            // Identifier-alias admission (see the header note and
            // IdentRegionBorrowScan): identity-keyed like the field
            // lane, so it also runs on an incomplete name-based walk.
            // The candidate must never be plain-written and read only
            // in its declaring frame; the source must never be
            // plain-written unit-wide, must not be a `ref` parameter,
            // and must outlive the alias (same frame, frame-local
            // reads; or a non-exported const global). Neither binding
            // may be mentioned in a parameter default (the source only
            // when it is not a const global: a const slot's value and
            // storage are stable wherever a default reads it). The
            // shape mirrors the field lane, a declared type must be
            // exactly the binding type, and the region scan must find
            // no slot-reseating construct after the declarator.
            if (const auto cand = findIdentCandidate(
                    *block, i, sema_, facts.blockFrames[b])) {
                const CppInfo ci = bindingCpp(*cand->d);
                const std::uint32_t candBinding = cand->d->nodeId;
                const std::uint32_t srcBinding = cand->sourceBinding;
                bool framesOk = !useScan.sawAsOrNonNull &&
                                useScan.writtenPlain.count(candBinding) == 0 &&
                                useScan.writtenPlain.count(srcBinding) == 0 &&
                                useScan.refParams.count(srcBinding) == 0 &&
                                // An ordinary borrowed parameter spells
                                // `T&`, not `Ref<T>`: binding
                                // `const Ref<T>& q = p` would be
                                // ill-typed. Identity-borrowed
                                // parameters spell `const Ref<T>&`.
                                !(nonOwningParamDecls_.count(srcBinding) !=
                                      0 &&
                                  identityBorrowParamDecls_.count(
                                      srcBinding) == 0) &&
                                fieldRefShapeOk(ci);
                const bool srcGlobal = constGlobals.count(srcBinding) != 0;
                if (framesOk && srcGlobal) {
                    framesOk = exportedBindings.count(srcBinding) == 0;
                    const auto frameIt = useScan.declFrame.find(srcBinding);
                    if (frameIt == useScan.declFrame.end() ||
                        frameIt->second != 0) {
                        framesOk = false;
                    }
                } else if (framesOk) {
                    const auto frameIt = useScan.declFrame.find(srcBinding);
                    if (frameIt == useScan.declFrame.end() ||
                        frameIt->second != cand->depth) {
                        framesOk = false;
                    } else {
                        const auto rangeIt = useScan.reads.find(srcBinding);
                        if (rangeIt == useScan.reads.end() ||
                            rangeIt->second.min != frameIt->second ||
                            rangeIt->second.max != frameIt->second) {
                            framesOk = false;
                        }
                    }
                }
                if (framesOk) {
                    const auto rangeIt = useScan.reads.find(candBinding);
                    if (rangeIt != useScan.reads.end() &&
                        (rangeIt->second.min != cand->depth ||
                         rangeIt->second.max != cand->depth)) {
                        framesOk = false;
                    }
                }
                if (framesOk && cand->d->type) {
                    std::optional<Type> announced = typeOfNode(*cand->d->type);
                    if (!announced) {
                        announced = resolvedBindingType(*cand->d);
                    }
                    if (!announced || announced->isUnknown() ||
                        announced->isError() || *announced != ci.type) {
                        framesOk = false;
                    }
                }
                if (framesOk) {
                    std::unordered_set<std::uint32_t> seek{candBinding};
                    if (!srcGlobal) seek.insert(srcBinding);
                    for (const Expr* def : useScan.paramDefaults) {
                        if (def == nullptr) continue;
                        BindingMentionScan mention(sema_, seek);
                        mention.walk(*def);
                        if (mention.found) {
                            framesOk = false;
                            break;
                        }
                    }
                }
                if (framesOk &&
                    identRegionFactsSafe(*cand, sema_, *block, i)) {
                    arrayRefDecls_.insert(cand->d->nodeId);
                }
            }
        }
    }

    // Owning-root post-pass (see `rootOwning` above): purge every
    // admitted field candidate whose root ended the pass admitted as
    // a reference, non-owning or identity-borrowed parameter, even
    // when that root was admitted only after the candidate itself
    // was considered. The snapshot keeps a chain purge transitive.
    {
        const std::unordered_set<std::uint32_t> admitted = arrayRefDecls_;
        for (const auto& entry : fieldRootByDecl) {
            if (admitted.count(entry.first) == 0) continue;
            const std::uint32_t root = entry.second;
            if (admitted.count(root) != 0 ||
                nonOwningParamDecls_.count(root) != 0 ||
                identityBorrowParamDecls_.count(root) != 0) {
                arrayRefDecls_.erase(entry.first);
            }
        }
    }
}

}  // namespace cp3
