// cp3-lint: allow-file-size - the proof, its walk and the value analysis share facts.
// =============================================================================
// src/codegen/src/support/core/narrow_arrays.cpp - private byte arrays.
//
// An `i64[]`/`number[]` binding whose elements are provably always in
// [0, 255] stores `Array<std::uint8_t>` instead of `Array<std::int64_t>` /
// `Array<double>`: a quarter of the memory traffic on the motivating
// k-nucleotide trace (`seq`, 200000 pushed base codes read back by index).
// The cp3 type does not change; only the storage spelling does. Every
// store is wrapped in `checked::narrow<std::uint8_t>(v, "u8")` (traps on
// out-of-range instead of truncating) and every read widens with
// `static_cast<elem>(arrayAt<std::uint8_t>(...))`.
//
// The proof is whole-unit and complete-or-nothing, mirroring
// support/core/array_refs.cpp: a construct the walk does not model
// rejects every candidate. A candidate is accepted only when:
//
//   * it is a plain declarator with an `i64[]`/`number[]` type - an
//     annotation, when present, is exactly `elem[]`;
//   * its initializer is `[]`, a literal whose elements are all proven
//     in range below, or an `Array(...)` form (the length form
//     default-fills zeros; the multi-argument form is a literal);
//   * it is never exported (directly or by name) and its name is never
//     an unresolved identifier anywhere in the unit;
//   * every use in the unit, classified by sema's `resolvedBindings`
//     (so shadowing cannot smuggle a use past the proof), is one of:
//     a non-optional index read, a plain `=` index write, a `.length`
//     read, or a single-argument `push(...)` - always in the frame that
//     declares the binding. Everything else (a value read of the array
//     itself, a call/new argument, a return, an alias declarator, a
//     reassignment, a compound or `++` element write, any other method
//     including `fill`/`sort`/`pop`/`splice`, a `for...of` source, a
//     spread, storage into a container, a nested-frame capture, an
//     optional chain) rejects the candidate.
//
// Value proof (`[0, 255]`, integral): interval arithmetic over `+ - *`
// from proved-value sources - integral literals, the numeric const
// tables (`numericConstBindings_`, sema's folded static initializers),
// whole-life write analysis of scalar bindings, `u8`-typed bindings by
// type - plus `%` with a proven-nonneg integral dividend and a literal
// modulus in [1, 256], both branches of a conditional/logical, and
// `parseTo`/`as` conversions (a `u8` target is in range by type; any
// other numeric target preserves a proven argument range - the
// conversion throws rather than truncates, so a stored value equals
// the argument whenever the store executes). Loop counters bounded by
// a literal condition prove by a dedicated whole-life counter rule
// (one step site, in the bounding loop; see the counter pass in
// `analyzeNarrowU8Arrays`). Reads of other arrays/objects are never a
// proof source in v1.
//
// Emission consumers of `narrowU8ArrayDecls_`: the declarator spelling
// and initializer (emit/decl/stmt.cpp, emit/decl/module_var.cpp), the
// index read/write widening (src/language/typed-arrays/
// codegen_methods.cpp: emitFamilyIndexRead / familyIndexWriteText,
// snapshot branches skipped) and the push arm
// (src/language/arrays/codegen_methods.cpp). Loop snapshots in
// emit/control/control.cpp spell the raw element pointer with the
// original element type, so the snapshot planners there skip narrowed
// receivers (`narrowU8ArrayDecls_` check beside the stack-value skip);
// the typed-arrays branches above also bypass the snapshot fast path
// for a narrowed receiver as a second belt.
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/host/native_types.hpp"
#include "detail/generator/family.h"

namespace cp3 {

using namespace detail;

namespace {

// -----------------------------------------------------------------------------
// Integer intervals. Endpoints saturate far beyond any value the proof
// accepts; arithmetic that would leave the safe band reports unknown
// (fail closed) instead of overflowing `__int128`.
// -----------------------------------------------------------------------------
struct Interval {
    __int128 lo = 0;
    __int128 hi = 0;
    bool operator==(const Interval& other) const {
        return lo == other.lo && hi == other.hi;
    }
};

using OptInterval = std::optional<Interval>;

constexpr __int128 kIntervalCap = static_cast<__int128>(1) << 118;
constexpr __int128 kMulCap = static_cast<__int128>(1) << 60;

__int128 abs128(__int128 v) { return v < 0 ? -v : v; }

OptInterval intervalAdd(const Interval& a, const Interval& b) {
    if (abs128(a.lo) > kIntervalCap || abs128(a.hi) > kIntervalCap ||
        abs128(b.lo) > kIntervalCap || abs128(b.hi) > kIntervalCap) {
        return std::nullopt;
    }
    return Interval{a.lo + b.lo, a.hi + b.hi};
}

OptInterval intervalNeg(const Interval& a) {
    if (abs128(a.lo) > kIntervalCap || abs128(a.hi) > kIntervalCap) {
        return std::nullopt;
    }
    return Interval{-a.hi, -a.lo};
}

OptInterval intervalSub(const Interval& a, const Interval& b) {
    const OptInterval neg = intervalNeg(b);
    if (!neg) return std::nullopt;
    return intervalAdd(a, *neg);
}

OptInterval intervalMul(const Interval& a, const Interval& b) {
    const auto zero = [](const Interval& v) { return v.lo == 0 && v.hi == 0; };
    if (zero(a) || zero(b)) return Interval{0, 0};
    if (abs128(a.lo) > kMulCap || abs128(a.hi) > kMulCap ||
        abs128(b.lo) > kMulCap || abs128(b.hi) > kMulCap) {
        return std::nullopt;
    }
    const __int128 products[4] = {a.lo * b.lo, a.lo * b.hi, a.hi * b.lo,
                                  a.hi * b.hi};
    __int128 lo = products[0];
    __int128 hi = products[0];
    for (const __int128 p : products) {
        lo = std::min(lo, p);
        hi = std::max(hi, p);
    }
    return Interval{lo, hi};
}

OptInterval intervalShift(const Interval& a, __int128 by) {
    if (abs128(a.lo) > kIntervalCap || abs128(a.hi) > kIntervalCap) {
        return std::nullopt;
    }
    return Interval{a.lo + by, a.hi + by};
}

OptInterval intervalHull(const Interval& a, const Interval& b) {
    return Interval{std::min(a.lo, b.lo), std::max(a.hi, b.hi)};
}

// A double that is an exactly representable integer in the proof band.
std::optional<__int128> integralDouble(const double v) {
    if (!std::isfinite(v) || std::trunc(v) != v) return std::nullopt;
    if (v < -4503599627370496.0 || v > 4503599627370496.0) return std::nullopt;
    return static_cast<__int128>(static_cast<std::int64_t>(v));
}

// -----------------------------------------------------------------------------
// Whole-unit scan facts (mirrors the array_refs.cpp walk, keyed by sema
// binding ids instead of names so a shadowed name cannot hide a use).
// Uses are recorded against the raw `resolvedBindings` value for the
// identifier; raw ids are translated to declarator canons after the
// walk, which also covers uses scanned before their declaration.
// -----------------------------------------------------------------------------
struct DeclRecord {
    const VariableDeclarator* d = nullptr;
    std::uint32_t canon = 0;  // the declarator's node id
    std::uint32_t identId = 0;
    std::string name;
    bool plainId = false;
    int frame = 0;
    bool exportedDirect = false;
};

struct ScalarWrite {
    const Expr* value = nullptr;  // assignment RHS (null for updates)
    AssignOp op = AssignOp::Assign;
    bool isUpdate = false;
    bool inc = true;  // update direction
    int frame = 0;
    const Node* loop = nullptr;  // innermost enclosing loop, if any
};

struct ArgSite {
    const CallExpr* call = nullptr;  // null for `new`
    bool spread = false;
    bool isNew = false;
};

struct CanonFacts {
    int minDepth = std::numeric_limits<int>::max();
    int maxDepth = -1;
    bool bad = false;               // a disallowed candidate use
    bool bindingWritten = false;    // the binding itself is rebound
    bool scalarDisqualified = false;
    std::vector<const Expr*> elemWrites;
    std::vector<const Expr*> pushes;
    std::vector<ScalarWrite> scalarWrites;
    std::vector<ArgSite> argSites;
};

struct Facts {
    const SemaResult* sema = nullptr;
    bool complete = true;
    int depth = 0;  // frame depth: 0 module, +1 per function/arrow
    bool inExport = false;
    const Node* loop = nullptr;  // innermost enclosing loop node
    std::vector<std::uint32_t> targets;  // scalar-write targets (dep edges)
    std::unordered_map<std::uint32_t, DeclRecord> decls;
    std::vector<std::uint32_t> declOrder;
    std::unordered_map<std::uint32_t, CanonFacts> byRaw;
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>> deps;
    std::unordered_map<std::uint32_t, std::uint32_t> mergeExtra;  // param idents
    std::unordered_set<std::uint32_t> paramRaws;
    std::unordered_set<std::string> exportedNames;
    std::unordered_set<std::string> unresolvedNames;
};

void scanStmt(const Stmt& st, Facts& f);
void scanExpr(const Expr& e, Facts& f);

std::uint32_t rawBindingOf(const Facts& f, const Identifier& id) {
    const auto it = f.sema->resolvedBindings.find(id.nodeId);
    return it == f.sema->resolvedBindings.end() ? 0 : it->second;
}

void noteUse(Facts& f, std::uint32_t raw) {
    if (raw == 0) return;
    CanonFacts& cf = f.byRaw[raw];
    cf.minDepth = std::min(cf.minDepth, f.depth);
    cf.maxDepth = std::max(cf.maxDepth, f.depth);
}

void noteReadEdge(Facts& f, std::uint32_t raw) {
    if (raw == 0) return;
    // Every enclosing write target: a nested write's value reads feed
    // the outer write's value too.
    for (const std::uint32_t target : f.targets) {
        f.deps[target].insert(raw);
    }
}

// A plain value read of a binding: allowed for scalars (it may feed a
// value proof), disqualifying for a candidate array.
void scanPlainRead(const Identifier& id, Facts& f) {
    const std::uint32_t raw = rawBindingOf(f, id);
    if (raw == 0) {
        f.unresolvedNames.insert(id.name);
        return;
    }
    noteUse(f, raw);
    noteReadEdge(f, raw);
    f.byRaw[raw].bad = true;
}

// An allowed-use occurrence (index/length object, push receiver):
// records the use without the plain-read disqualification.
void scanObjectUse(const Identifier& id, Facts& f) {
    const std::uint32_t raw = rawBindingOf(f, id);
    if (raw == 0) {
        f.unresolvedNames.insert(id.name);
        return;
    }
    noteUse(f, raw);
    noteReadEdge(f, raw);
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

// Index subexpressions inside a member/index write target chain.
void scanChainParts(const Expr& e, Facts& f) {
    if (e.kind == NodeKind::IndexExpr) {
        const auto& ix = static_cast<const IndexExpr&>(e);
        if (ix.index) scanExpr(*ix.index, f);
        if (ix.object) scanChainParts(*ix.object, f);
        return;
    }
    if (e.kind == NodeKind::MemberExpr) {
        const auto& m = static_cast<const MemberExpr&>(e);
        if (m.object) scanChainParts(*m.object, f);
        return;
    }
    if (e.kind == NodeKind::Identifier) return;  // the root, accounted by caller
    scanExpr(e, f);
}

// A write rooted at a binding through a member/index chain: disqualifies
// the root as a candidate and as a proven scalar.
void scanRootedWrite(const Expr& target, Facts& f) {
    if (const Identifier* root = rootIdentifier(target)) {
        const std::uint32_t raw = rawBindingOf(f, *root);
        if (raw != 0) {
            noteUse(f, raw);
            CanonFacts& cf = f.byRaw[raw];
            cf.bad = true;
            cf.scalarDisqualified = true;
        } else {
            f.unresolvedNames.insert(root->name);
        }
    }
    scanChainParts(target, f);
}

void scanLiteralPatternWrite(const Expr& e, Facts& f);

// A destructuring-assignment target spelled as a literal (`[a, t[0]] = v`):
// the parser reads the target as an array/object literal whose elements
// are the write targets, so identifier elements are binding writes and
// member/index elements are rooted writes, exactly as in a pattern.
void scanPatternWrite(const Node& n, Facts& f) {
    switch (n.kind) {
        case NodeKind::Identifier: {
            const auto& id = static_cast<const Identifier&>(n);
            const std::uint32_t raw = rawBindingOf(f, id);
            if (raw != 0) {
                noteUse(f, raw);
                CanonFacts& cf = f.byRaw[raw];
                cf.bindingWritten = true;
                cf.scalarDisqualified = true;
            } else {
                f.unresolvedNames.insert(id.name);
            }
            return;
        }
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
        case NodeKind::MemberExpr:
        case NodeKind::IndexExpr:
            scanRootedWrite(static_cast<const Expr&>(n), f);
            return;
        case NodeKind::ArrayLiteral:
        case NodeKind::ObjectLiteral:
            scanLiteralPatternWrite(static_cast<const Expr&>(n), f);
            return;
        default:
            f.complete = false;
            return;
    }
}

void scanLiteralPatternWrite(const Expr& e, Facts& f) {
    switch (e.kind) {
        case NodeKind::Identifier: {
            const auto& id = static_cast<const Identifier&>(e);
            const std::uint32_t raw = rawBindingOf(f, id);
            if (raw != 0) {
                noteUse(f, raw);
                CanonFacts& cf = f.byRaw[raw];
                cf.bindingWritten = true;
                cf.scalarDisqualified = true;
            } else {
                f.unresolvedNames.insert(id.name);
            }
            return;
        }
        case NodeKind::ArrayLiteral: {
            const auto& lit = static_cast<const ArrayLiteral&>(e);
            for (const auto& el : lit.elements) {
                if (!el) continue;
                if (el->kind == NodeKind::SpreadElement) {
                    const auto& sp = static_cast<const SpreadElement&>(*el);
                    if (sp.argument) scanLiteralPatternWrite(*sp.argument, f);
                } else {
                    scanLiteralPatternWrite(*el, f);
                }
            }
            return;
        }
        case NodeKind::ObjectLiteral: {
            const auto& lit = static_cast<const ObjectLiteral&>(e);
            for (const auto& prop : lit.properties) {
                if (!prop) continue;
                if (prop->computed && prop->key) scanExpr(*prop->key, f);
                if (prop->value) scanLiteralPatternWrite(*prop->value, f);
            }
            return;
        }
        case NodeKind::AssignmentExpr: {
            // A default (`[a = expr] = ...`): the target is written with
            // the default when the source element is undefined.
            const auto& a = static_cast<const AssignmentExpr&>(e);
            if (a.target) scanLiteralPatternWrite(*a.target, f);
            if (a.value) scanExpr(*a.value, f);
            return;
        }
        case NodeKind::MemberExpr:
        case NodeKind::IndexExpr:
            scanRootedWrite(e, f);
            return;
        default:
            f.complete = false;
            return;
    }
}

void collectPatternIds(const Node& n, std::vector<const Identifier*>& out) {
    switch (n.kind) {
        case NodeKind::Identifier:
            out.push_back(&static_cast<const Identifier&>(n));
            return;
        case NodeKind::AssignmentPattern: {
            const auto& ap = static_cast<const AssignmentPattern&>(n);
            if (ap.left) collectPatternIds(*ap.left, out);
            return;
        }
        case NodeKind::RestElement: {
            const auto& re = static_cast<const RestElement&>(n);
            if (re.argument) collectPatternIds(*re.argument, out);
            return;
        }
        case NodeKind::ArrayPattern: {
            const auto& ap = static_cast<const ArrayPattern&>(n);
            for (const auto& el : ap.elements) {
                if (el) collectPatternIds(*el, out);
            }
            if (ap.rest) collectPatternIds(*ap.rest, out);
            return;
        }
        case NodeKind::ObjectPattern: {
            const auto& op = static_cast<const ObjectPattern&>(n);
            for (const auto& prop : op.properties) {
                if (prop && prop->value) collectPatternIds(*prop->value, out);
            }
            if (op.rest) collectPatternIds(*op.rest, out);
            return;
        }
        default:
            return;
    }
}

// Default expressions and computed keys inside a binding pattern: they
// are ordinary reads and must not hide a use from the classification.
void scanPatternDefaults(const Node& n, Facts& f) {
    switch (n.kind) {
        case NodeKind::AssignmentPattern: {
            const auto& ap = static_cast<const AssignmentPattern&>(n);
            if (ap.right) scanExpr(*ap.right, f);
            if (ap.left) scanPatternDefaults(*ap.left, f);
            return;
        }
        case NodeKind::RestElement: {
            const auto& re = static_cast<const RestElement&>(n);
            if (re.argument) scanPatternDefaults(*re.argument, f);
            return;
        }
        case NodeKind::ArrayPattern: {
            const auto& ap = static_cast<const ArrayPattern&>(n);
            for (const auto& el : ap.elements) {
                if (el) scanPatternDefaults(*el, f);
            }
            if (ap.rest) scanPatternDefaults(*ap.rest, f);
            return;
        }
        case NodeKind::ObjectPattern: {
            const auto& op = static_cast<const ObjectPattern&>(n);
            for (const auto& prop : op.properties) {
                if (!prop) continue;
                if (prop->computed && prop->key) scanExpr(*prop->key, f);
                if (prop->value) scanPatternDefaults(*prop->value, f);
            }
            if (op.rest) scanPatternDefaults(*op.rest, f);
            return;
        }
        default:
            return;
    }
}

void scanParams(const ParamList& params, Facts& f) {
    for (const auto& p : params) {
        if (!p) {
            f.complete = false;
            continue;
        }
        f.paramRaws.insert(p->nodeId);
        if (p->name) {
            scanPatternDefaults(*p->name, f);
            std::vector<const Identifier*> ids;
            collectPatternIds(*p->name, ids);
            for (const Identifier* id : ids) {
                if (id->nodeId != 0) f.mergeExtra[id->nodeId] = p->nodeId;
            }
        }
        if (p->defaultValue) scanExpr(*p->defaultValue, f);
    }
}

void scanFunction(const FunctionDeclaration& fd, Facts& f) {
    const int saved = f.depth;
    ++f.depth;
    scanParams(fd.params, f);
    if (fd.body) scanStmt(*fd.body, f);
    f.depth = saved;
}

void scanArrow(const ArrowFunction& af, Facts& f) {
    const int saved = f.depth;
    ++f.depth;
    scanParams(af.params, f);
    if (!af.body) {
        f.complete = false;
        f.depth = saved;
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
}

void scanExprList(const ExprList& xs, Facts& f) {
    for (const auto& x : xs) {
        if (x) scanExpr(*x, f);
    }
}

void recordArgSites(const ExprList& args, const CallExpr* call, bool isNew,
                    Facts& f) {
    for (const auto& argPtr : args) {
        if (!argPtr) continue;
        const Expr* arg = argPtr.get();
        bool spread = false;
        const Expr* inner = arg;
        if (arg->kind == NodeKind::SpreadElement) {
            spread = true;
            inner = static_cast<const SpreadElement&>(*arg).argument.get();
        }
        // `as` / `!` wrappers emit the bare identifier, so a wrapped arg
        // reaches a `ref` parameter exactly like a direct one; unwrap
        // before the identifier test or the site is never recorded.
        while (inner != nullptr &&
               (inner->kind == NodeKind::AsExpr ||
                inner->kind == NodeKind::NonNullExpr)) {
            inner = inner->kind == NodeKind::AsExpr
                        ? static_cast<const AsExpr&>(*inner).expression.get()
                        : static_cast<const NonNullExpr&>(*inner)
                              .expression.get();
        }
        if (inner == nullptr || inner->kind != NodeKind::Identifier) continue;
        const auto& id = static_cast<const Identifier&>(*inner);
        const std::uint32_t raw = rawBindingOf(f, id);
        if (raw != 0) {
            f.byRaw[raw].argSites.push_back(ArgSite{call, spread, isNew});
        }
    }
}

void scanAssignmentExpr(const AssignmentExpr& a, Facts& f) {
    if (!a.target) {
        f.complete = false;
        return;
    }
    const Expr& t = *a.target;
    if (t.kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(t);
        const std::uint32_t raw = rawBindingOf(f, id);
        if (raw != 0) {
            noteUse(f, raw);
            CanonFacts& cf = f.byRaw[raw];
            cf.bindingWritten = true;
            if (a.op == AssignOp::Assign || a.op == AssignOp::Add ||
                a.op == AssignOp::Subtract || a.op == AssignOp::Multiply) {
                cf.scalarWrites.push_back(
                    ScalarWrite{a.value.get(), a.op, false, true, f.depth, f.loop});
            } else {
                cf.scalarDisqualified = true;
            }
            f.targets.push_back(raw);
            if (a.value) scanExpr(*a.value, f);
            f.targets.pop_back();
        } else {
            f.unresolvedNames.insert(id.name);
            if (a.value) scanExpr(*a.value, f);
        }
        return;
    }
    if (t.kind == NodeKind::IndexExpr) {
        const auto& ix = static_cast<const IndexExpr&>(t);
        if (!ix.optional && ix.object && ix.object->kind == NodeKind::Identifier &&
            ix.index) {
            const auto& id = static_cast<const Identifier&>(*ix.object);
            const std::uint32_t raw = rawBindingOf(f, id);
            if (raw != 0) {
                noteUse(f, raw);
                noteReadEdge(f, raw);
                CanonFacts& cf = f.byRaw[raw];
                if (a.op == AssignOp::Assign) {
                    cf.elemWrites.push_back(a.value.get());
                } else {
                    cf.bad = true;  // compound element write
                }
            } else {
                f.unresolvedNames.insert(id.name);
            }
            scanExpr(*ix.index, f);
            if (a.value) scanExpr(*a.value, f);
            return;
        }
    }
    if (t.kind == NodeKind::MemberExpr || t.kind == NodeKind::IndexExpr) {
        scanRootedWrite(t, f);
        if (a.value) scanExpr(*a.value, f);
        return;
    }
    if (t.kind == NodeKind::ArrayLiteral || t.kind == NodeKind::ObjectLiteral) {
        scanLiteralPatternWrite(t, f);
        if (a.value) scanExpr(*a.value, f);
        return;
    }
    if (t.kind == NodeKind::ArrayPattern || t.kind == NodeKind::ObjectPattern ||
        t.kind == NodeKind::AssignmentPattern ||
        t.kind == NodeKind::RestElement) {
        scanPatternWrite(t, f);
        if (a.value) scanExpr(*a.value, f);
        return;
    }
    f.complete = false;
    if (a.value) scanExpr(*a.value, f);
}

void scanCallExpr(const CallExpr& c, Facts& f) {
    recordArgSites(c.arguments, &c, false, f);
    if (c.callee && c.callee->kind == NodeKind::MemberExpr && !c.optional) {
        const auto& m = static_cast<const MemberExpr&>(*c.callee);
        if (!m.optional && m.object && m.object->kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(*m.object);
            const bool singlePush =
                m.property == "push" && c.arguments.size() == 1 &&
                c.arguments.front() != nullptr &&
                c.arguments.front()->kind != NodeKind::SpreadElement;
            const std::uint32_t raw = rawBindingOf(f, id);
            if (raw != 0) {
                noteUse(f, raw);
                noteReadEdge(f, raw);
                if (singlePush) {
                    f.byRaw[raw].pushes.push_back(c.arguments.front().get());
                } else {
                    // Any other method (fill/sort/pop/... or a malformed
                    // push) disqualifies a candidate receiver.
                    f.byRaw[raw].bad = true;
                }
            } else {
                f.unresolvedNames.insert(id.name);
            }
            if (singlePush) {
                scanExpr(*c.arguments.front(), f);
            } else {
                scanExprList(c.arguments, f);
            }
            return;
        }
    }
    if (c.callee) scanExpr(*c.callee, f);
    scanExprList(c.arguments, f);
}

void scanNewExpr(const NewExpr& n, Facts& f) {
    recordArgSites(n.arguments, nullptr, true, f);
    if (n.callee) scanExpr(*n.callee, f);
    scanExprList(n.arguments, f);
}

void scanUpdateExpr(const UpdateExpr& u, Facts& f) {
    if (!u.operand) {
        f.complete = false;
        return;
    }
    if (u.operand->kind == NodeKind::Identifier) {
        const auto& id = static_cast<const Identifier&>(*u.operand);
        const std::uint32_t raw = rawBindingOf(f, id);
        if (raw != 0) {
            noteUse(f, raw);
            noteReadEdge(f, raw);
            CanonFacts& cf = f.byRaw[raw];
            cf.bindingWritten = true;
            cf.scalarWrites.push_back(ScalarWrite{
                nullptr, AssignOp::Assign, true,
                u.op == UpdateOp::Increment, f.depth, f.loop});
        } else {
            f.unresolvedNames.insert(id.name);
        }
        return;
    }
    if (u.operand->kind == NodeKind::MemberExpr ||
        u.operand->kind == NodeKind::IndexExpr) {
        scanRootedWrite(*u.operand, f);
        return;
    }
    scanExpr(*u.operand, f);
}

void scanUnaryExpr(const UnaryExpr& u, Facts& f) {
    if (!u.operand) {
        f.complete = false;
        return;
    }
    if (u.op == UnaryOp::Delete) {
        if (u.operand->kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(*u.operand);
            const std::uint32_t raw = rawBindingOf(f, id);
            if (raw != 0) {
                noteUse(f, raw);
                CanonFacts& cf = f.byRaw[raw];
                cf.bad = true;
                cf.bindingWritten = true;
                cf.scalarDisqualified = true;
            } else {
                f.unresolvedNames.insert(id.name);
            }
            return;
        }
        if (u.operand->kind == NodeKind::MemberExpr ||
            u.operand->kind == NodeKind::IndexExpr) {
            scanRootedWrite(*u.operand, f);
            return;
        }
    }
    scanExpr(*u.operand, f);
}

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
        case NodeKind::Identifier:
            scanPlainRead(static_cast<const Identifier&>(e), f);
            return;
        case NodeKind::TemplateLiteral:
            scanExprList(static_cast<const TemplateLiteral&>(e).expressions, f);
            return;
        case NodeKind::ArrayLiteral:
            scanExprList(static_cast<const ArrayLiteral&>(e).elements, f);
            return;
        case NodeKind::ObjectLiteral: {
            const auto& ol = static_cast<const ObjectLiteral&>(e);
            for (const auto& prop : ol.properties) {
                if (!prop) continue;
                if (prop->computed && prop->key) scanExpr(*prop->key, f);
                if (prop->value) scanExpr(*prop->value, f);
            }
            return;
        }
        case NodeKind::MemberExpr: {
            const auto& m = static_cast<const MemberExpr&>(e);
            if (!m.object) {
                f.complete = false;
                return;
            }
            if (!m.optional && m.property == "length" &&
                m.object->kind == NodeKind::Identifier) {
                scanObjectUse(static_cast<const Identifier&>(*m.object), f);
                return;
            }
            scanExpr(*m.object, f);
            return;
        }
        case NodeKind::IndexExpr: {
            const auto& ix = static_cast<const IndexExpr&>(e);
            if (!ix.object) {
                f.complete = false;
                return;
            }
            if (ix.object->kind == NodeKind::Identifier) {
                const auto& id = static_cast<const Identifier&>(*ix.object);
                const std::uint32_t raw = rawBindingOf(f, id);
                if (raw != 0) {
                    noteUse(f, raw);
                    noteReadEdge(f, raw);
                    if (ix.optional) f.byRaw[raw].bad = true;
                } else {
                    f.unresolvedNames.insert(id.name);
                }
            } else {
                scanExpr(*ix.object, f);
            }
            if (ix.index) scanExpr(*ix.index, f);
            return;
        }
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
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(e);
            if (b.left) scanExpr(*b.left, f);
            if (b.right) scanExpr(*b.right, f);
            return;
        }
        case NodeKind::LogicalExpr: {
            const auto& l = static_cast<const LogicalExpr&>(e);
            if (l.left) scanExpr(*l.left, f);
            if (l.right) scanExpr(*l.right, f);
            return;
        }
        case NodeKind::ConditionalExpr: {
            const auto& c = static_cast<const ConditionalExpr&>(e);
            if (c.condition) scanExpr(*c.condition, f);
            if (c.whenTrue) scanExpr(*c.whenTrue, f);
            if (c.whenFalse) scanExpr(*c.whenFalse, f);
            return;
        }
        case NodeKind::AssignmentExpr:
            scanAssignmentExpr(static_cast<const AssignmentExpr&>(e), f);
            return;
        case NodeKind::ArrowFunction:
            scanArrow(static_cast<const ArrowFunction&>(e), f);
            return;
        case NodeKind::AsExpr: {
            const auto& a = static_cast<const AsExpr&>(e);
            if (a.expression) scanExpr(*a.expression, f);
            return;
        }
        case NodeKind::NonNullExpr: {
            const auto& n = static_cast<const NonNullExpr&>(e);
            if (n.expression) scanExpr(*n.expression, f);
            return;
        }
        default:
            f.complete = false;
            return;
    }
}

void scanVariableDeclaration(const VariableDeclaration& vd, Facts& f) {
    for (const auto& d : vd.declarations) {
        if (!d || !d->id) {
            f.complete = false;
            continue;
        }
        if (d->nodeId == 0) {
            // Unassigned ids cannot key the proof; scan uses fail-closed.
            if (d->init) scanExpr(*d->init, f);
            continue;
        }
        DeclRecord rec;
        rec.d = d.get();
        rec.canon = d->nodeId;
        rec.frame = f.depth;
        rec.exportedDirect = f.inExport;
        rec.plainId = d->id->kind == NodeKind::Identifier;
        if (rec.plainId) {
            const auto& id = static_cast<const Identifier&>(*d->id);
            rec.name = id.name;
            rec.identId = id.nodeId;
        }
        f.decls[rec.canon] = rec;
        f.declOrder.push_back(rec.canon);
        if (!rec.plainId) {
            // Pattern bindings share the declarator id and carry values
            // this proof does not model.
            f.byRaw[rec.canon].scalarDisqualified = true;
            scanPatternDefaults(*d->id, f);
        }
        if (d->init) {
            if (rec.plainId) {
                f.targets.push_back(rec.canon);
                scanExpr(*d->init, f);
                f.targets.pop_back();
            } else {
                scanExpr(*d->init, f);
            }
        }
    }
}

void scanForEachStmt(const Stmt& st, Facts& f) {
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
    const Node* saved = f.loop;
    f.loop = &st;
    if (right) scanExpr(*right, f);
    if (left) {
        if (left->kind == NodeKind::VariableDeclaration) {
            const auto& vd = static_cast<const VariableDeclaration&>(*left);
            scanVariableDeclaration(vd, f);
            // The iteration writes the loop binding with values this
            // proof does not model.
            for (const auto& d : vd.declarations) {
                if (!d || d->nodeId == 0) continue;
                CanonFacts& cf = f.byRaw[d->nodeId];
                cf.bindingWritten = true;
                cf.scalarDisqualified = true;
            }
        } else if (left->kind == NodeKind::Identifier) {
            const auto& id = static_cast<const Identifier&>(*left);
            const std::uint32_t raw = rawBindingOf(f, id);
            if (raw != 0) {
                noteUse(f, raw);
                CanonFacts& cf = f.byRaw[raw];
                cf.bindingWritten = true;
                cf.scalarDisqualified = true;
            } else {
                f.unresolvedNames.insert(id.name);
            }
        } else if (left->kind == NodeKind::ArrayPattern ||
                   left->kind == NodeKind::ObjectPattern ||
                   left->kind == NodeKind::AssignmentPattern ||
                   left->kind == NodeKind::RestElement) {
            scanPatternWrite(*left, f);
        } else if (auto* target = dynamic_cast<const Expr*>(left)) {
            if (target->kind == NodeKind::ArrayLiteral ||
                target->kind == NodeKind::ObjectLiteral) {
                scanLiteralPatternWrite(*target, f);
            } else {
                scanRootedWrite(*target, f);
            }
        } else {
            f.complete = false;
        }
    }
    if (body) scanStmt(*body, f);
    f.loop = saved;
}

void scanStmt(const Stmt& st, Facts& f) {
    switch (st.kind) {
        case NodeKind::EmptyStatement:
        case NodeKind::BreakStatement:
        case NodeKind::ContinueStatement:
            return;
        case NodeKind::expressionstatement: {
            const auto& es = static_cast<const expressionstatement&>(st);
            if (es.expression) scanExpr(*es.expression, f);
            return;
        }
        case NodeKind::BlockStatement: {
            const auto& b = static_cast<const BlockStatement&>(st);
            for (const auto& child : b.body) {
                if (child) scanStmt(*child, f);
            }
            return;
        }
        case NodeKind::VariableDeclaration:
            scanVariableDeclaration(static_cast<const VariableDeclaration&>(st), f);
            return;
        case NodeKind::FunctionDeclaration:
            scanFunction(static_cast<const FunctionDeclaration&>(st), f);
            return;
        case NodeKind::ClassDeclaration:
            // Method bodies can reach unit locals; they are not walked.
            f.complete = false;
            return;
        case NodeKind::InterfaceDeclaration:
        case NodeKind::TypeAliasDeclaration:
            return;
        case NodeKind::EnumDeclaration: {
            const auto& en = static_cast<const EnumDeclaration&>(st);
            for (const auto& member : en.members) {
                if (member && member->initializer) {
                    scanExpr(*member->initializer, f);
                }
            }
            return;
        }
        case NodeKind::IfStatement: {
            const auto& is = static_cast<const IfStatement&>(st);
            if (is.condition) scanExpr(*is.condition, f);
            if (is.thenBranch) scanStmt(*is.thenBranch, f);
            if (is.elseBranch) scanStmt(*is.elseBranch, f);
            return;
        }
        case NodeKind::WhileStatement: {
            const auto& w = static_cast<const WhileStatement&>(st);
            const Node* saved = f.loop;
            f.loop = &w;
            if (w.condition) scanExpr(*w.condition, f);
            if (w.body) scanStmt(*w.body, f);
            f.loop = saved;
            return;
        }
        case NodeKind::DoWhileStatement: {
            const auto& dw = static_cast<const DoWhileStatement&>(st);
            const Node* saved = f.loop;
            f.loop = &dw;
            if (dw.body) scanStmt(*dw.body, f);
            if (dw.condition) scanExpr(*dw.condition, f);
            f.loop = saved;
            return;
        }
        case NodeKind::ForStatement: {
            const auto& fs = static_cast<const ForStatement&>(st);
            const Node* saved = f.loop;
            f.loop = &fs;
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
            if (fs.body) scanStmt(*fs.body, f);
            f.loop = saved;
            return;
        }
        case NodeKind::ForOfStatement:
        case NodeKind::ForInStatement:
            scanForEachStmt(st, f);
            return;
        case NodeKind::SwitchStatement: {
            const auto& sw = static_cast<const SwitchStatement&>(st);
            if (sw.discriminant) scanExpr(*sw.discriminant, f);
            for (const auto& c : sw.cases) {
                if (!c) continue;
                if (c->test) scanExpr(*c->test, f);
                for (const auto& child : c->statements) {
                    if (child) scanStmt(*child, f);
                }
            }
            return;
        }
        case NodeKind::ReturnStatement: {
            const auto& r = static_cast<const ReturnStatement&>(st);
            if (r.argument) scanExpr(*r.argument, f);
            return;
        }
        case NodeKind::ThrowStatement: {
            const auto& t = static_cast<const ThrowStatement&>(st);
            if (t.argument) scanExpr(*t.argument, f);
            return;
        }
        case NodeKind::TryStatement: {
            const auto& ts = static_cast<const TryStatement&>(st);
            if (ts.tryBlock) scanStmt(*ts.tryBlock, f);
            if (ts.handler) {
                // The catch parameter resolves to binding id 0 in sema, so
                // its uses land in `unresolvedNames` (fail-closed by name);
                // pattern defaults are still ordinary reads.
                if (ts.handler->param) {
                    scanPatternDefaults(*ts.handler->param, f);
                }
                if (ts.handler->body) scanStmt(*ts.handler->body, f);
            }
            if (ts.finallyBlock) scanStmt(*ts.finallyBlock, f);
            return;
        }
        case NodeKind::LabeledStatement: {
            const auto& ls = static_cast<const LabeledStatement&>(st);
            if (ls.body) scanStmt(*ls.body, f);
            return;
        }
        case NodeKind::ImportDeclaration:
            return;
        case NodeKind::ExportDeclaration: {
            const auto& ed = static_cast<const ExportDeclaration&>(st);
            for (const auto& spec : ed.specifiers) {
                if (spec && !spec->local.empty()) {
                    f.exportedNames.insert(spec->local);
                }
            }
            const bool saved = f.inExport;
            f.inExport = true;
            if (ed.declaration) scanStmt(*ed.declaration, f);
            f.inExport = saved;
            if (ed.defaultExpr) scanExpr(*ed.defaultExpr, f);
            return;
        }
        default:
            f.complete = false;
            return;
    }
}

void mergeFacts(CanonFacts& dst, const CanonFacts& src) {
    dst.minDepth = std::min(dst.minDepth, src.minDepth);
    dst.maxDepth = std::max(dst.maxDepth, src.maxDepth);
    dst.bad = dst.bad || src.bad;
    dst.bindingWritten = dst.bindingWritten || src.bindingWritten;
    dst.scalarDisqualified = dst.scalarDisqualified || src.scalarDisqualified;
    dst.elemWrites.insert(dst.elemWrites.end(), src.elemWrites.begin(),
                          src.elemWrites.end());
    dst.pushes.insert(dst.pushes.end(), src.pushes.begin(), src.pushes.end());
    dst.scalarWrites.insert(dst.scalarWrites.end(), src.scalarWrites.begin(),
                            src.scalarWrites.end());
    dst.argSites.insert(dst.argSites.end(), src.argSites.begin(),
                        src.argSites.end());
}

}  // namespace

void Generator::analyzeNarrowU8Arrays(const Program& program) {
    narrowU8ArrayDecls_.clear();
    Facts facts;
    facts.sema = &sema_;
    for (const auto& stmt : program.body) {
        if (stmt) scanStmt(*stmt, facts);
    }
    if (!facts.complete) return;

    // Raw binding ids -> declarator canons (params keep their own ids).
    std::unordered_map<std::uint32_t, std::uint32_t> rawToCanon;
    for (const auto& [canon, rec] : facts.decls) {
        rawToCanon[canon] = canon;
        if (rec.plainId && rec.identId != 0) rawToCanon[rec.identId] = canon;
    }
    for (const auto& [raw, canon] : facts.mergeExtra) {
        rawToCanon.emplace(raw, canon);
    }
    const auto translate = [&rawToCanon](std::uint32_t raw) {
        const auto it = rawToCanon.find(raw);
        return it == rawToCanon.end() ? raw : it->second;
    };

    std::unordered_map<std::uint32_t, CanonFacts> byCanon;
    for (const auto& [raw, cf] : facts.byRaw) {
        const std::uint32_t canon = translate(raw);
        if (facts.decls.count(canon) == 0) continue;
        mergeFacts(byCanon[canon], cf);
    }
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>> deps;
    for (const auto& [target, refs] : facts.deps) {
        const std::uint32_t tc = translate(target);
        if (facts.decls.count(tc) == 0) continue;
        for (const std::uint32_t ref : refs) {
            const std::uint32_t rc = translate(ref);
            if (facts.decls.count(rc) != 0) deps[tc].insert(rc);
        }
    }

    // Compile-time numeric constants, normalized to declarator canons.
    std::unordered_map<std::uint32_t, double> constValues;
    for (const auto& [key, value] : numericConstBindings_) {
        constValues[translate(key)] = value;
    }
    for (const auto& [key, info] : sema_.staticInitializers) {
        if (info.kind == StaticInitializerInfo::Kind::Number) {
            constValues.emplace(translate(key), info.numberValue);
        }
    }

    const auto canonOfId = [this, &translate](const Identifier& id) {
        const auto it = sema_.resolvedBindings.find(id.nodeId);
        if (it == sema_.resolvedBindings.end()) return std::uint32_t{0};
        return translate(it->second);
    };

    std::unordered_map<std::uint32_t, std::optional<Type>> typeCache;
    const std::function<std::optional<Type>(std::uint32_t)> declaredTypeOf =
        [this, &facts, &typeCache](std::uint32_t canon) {
            const auto it = typeCache.find(canon);
            if (it != typeCache.end()) return it->second;
            std::optional<Type> result;
            const auto dit = facts.decls.find(canon);
            if (dit != facts.decls.end()) {
                result = resolvedBindingType(*dit->second.d);
            } else if (const auto sit = sema_.symbols.find(canon);
                       sit != sema_.symbols.end()) {
                result = sit->second.type;
            }
            typeCache.emplace(canon, result);
            return result;
        };

    // Tentative ranges during the fixpoint; proven ranges afterwards.
    // Counter ranges are consulted alongside (empty until that pass).
    std::unordered_map<std::uint32_t, Interval> ranges;
    std::unordered_map<std::uint32_t, Interval> counterRanges;

    const auto typeInterval = [](const Type& t) -> OptInterval {
        if (t.kind == TypeKind::Literal &&
            t.literalBase == TypeKind::Number) {
            if (const auto v = integralDouble(t.numberValue)) {
                return Interval{*v, *v};
            }
            return std::nullopt;
        }
        const Type base = t.literalBaseType();
        if (base.kind != TypeKind::Native) return std::nullopt;
        const NativeTypeInfo* row = nativeById(base.name);
        if (row == nullptr || row->cls != NativeClass::Integer) {
            return std::nullopt;
        }
        if (row->bits >= 128) {
            if (row->isSigned) {
                return Interval{-kIntervalCap, kIntervalCap};
            }
            return Interval{0, kIntervalCap};
        }
        const __int128 magnitude = static_cast<__int128>(1) << row->bits;
        if (row->isSigned) {
            const __int128 half = magnitude >> 1;
            return Interval{-half, half - 1};
        }
        return Interval{0, magnitude - 1};
    };

    const auto isParseToCall = [this, &facts](const CallExpr& c,
                                              const Expr*& argOut) {
        argOut = nullptr;
        if (c.optional || !c.callee || c.callee->kind != NodeKind::Identifier ||
            c.arguments.empty() || !c.arguments.front() ||
            c.arguments.front()->kind == NodeKind::SpreadElement) {
            return false;
        }
        const auto& callee = static_cast<const Identifier&>(*c.callee);
        if (callee.name != "parseTo") return false;
        // A user binding named `parseTo` shadows the builtin.
        if (const auto it = sema_.resolvedBindings.find(callee.nodeId);
            it != sema_.resolvedBindings.end() &&
            (facts.decls.count(it->second) != 0 ||
             facts.paramRaws.count(it->second) != 0)) {
            return false;
        }
        if (functions_.count("parseTo") != 0) return false;
        argOut = c.arguments.front().get();
        return true;
    };

    std::function<OptInterval(const Expr&)> rangeOf;
    std::function<bool(const Expr&)> integralKnown;
    std::function<bool(const Expr&)> nonnegOf;

    rangeOf = [&](const Expr& e) -> OptInterval {
        switch (e.kind) {
            case NodeKind::NumberLiteral: {
                if (const auto v = integralLiteralValue(e)) {
                    return Interval{static_cast<__int128>(*v),
                                    static_cast<__int128>(*v)};
                }
                return std::nullopt;
            }
            case NodeKind::Identifier: {
                const auto& id = static_cast<const Identifier&>(e);
                const std::uint32_t canon = canonOfId(id);
                if (canon != 0) {
                    if (const auto it = constValues.find(canon);
                        it != constValues.end()) {
                        if (const auto v = integralDouble(it->second)) {
                            return Interval{*v, *v};
                        }
                    }
                    if (const auto it = ranges.find(canon); it != ranges.end()) {
                        return it->second;
                    }
                    if (const auto it = counterRanges.find(canon);
                        it != counterRanges.end()) {
                        return it->second;
                    }
                    if (const auto t = declaredTypeOf(canon)) {
                        if (const OptInterval iv = typeInterval(*t)) return iv;
                    }
                    return std::nullopt;
                }
                return typeInterval(effectiveType(e));
            }
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(e);
                if (!u.operand) return std::nullopt;
                const OptInterval operand = rangeOf(*u.operand);
                if (!operand) return std::nullopt;
                if (u.op == UnaryOp::Plus) return operand;
                if (u.op == UnaryOp::Negate) return intervalNeg(*operand);
                if (u.op == UnaryOp::BitNot) {
                    return intervalShift(Interval{-operand->hi - 1, -operand->lo - 1}, 0);
                }
                return std::nullopt;
            }
            case NodeKind::BinaryExpr: {
                const auto& b = static_cast<const BinaryExpr&>(e);
                if (!b.left || !b.right) return std::nullopt;
                if (b.op == BinaryOp::Modulo) {
                    const auto modulus = integralLiteralValue(*b.right);
                    if (!modulus || *modulus < 1 || *modulus > 256) {
                        return std::nullopt;
                    }
                    if (!integralKnown(*b.left) || !nonnegOf(*b.left)) {
                        return std::nullopt;
                    }
                    return Interval{0, static_cast<__int128>(*modulus) - 1};
                }
                if (b.op != BinaryOp::Add && b.op != BinaryOp::Subtract &&
                    b.op != BinaryOp::Multiply) {
                    return std::nullopt;
                }
                const OptInterval l = rangeOf(*b.left);
                const OptInterval r = rangeOf(*b.right);
                if (!l || !r) return std::nullopt;
                if (b.op == BinaryOp::Add) return intervalAdd(*l, *r);
                if (b.op == BinaryOp::Subtract) return intervalSub(*l, *r);
                return intervalMul(*l, *r);
            }
            case NodeKind::LogicalExpr: {
                const auto& l = static_cast<const LogicalExpr&>(e);
                if (!l.left || !l.right) return std::nullopt;
                const OptInterval a = rangeOf(*l.left);
                const OptInterval b = rangeOf(*l.right);
                if (!a || !b) return std::nullopt;
                return intervalHull(*a, *b);
            }
            case NodeKind::ConditionalExpr: {
                const auto& c = static_cast<const ConditionalExpr&>(e);
                if (!c.whenTrue || !c.whenFalse) return std::nullopt;
                const OptInterval a = rangeOf(*c.whenTrue);
                const OptInterval b = rangeOf(*c.whenFalse);
                if (!a || !b) return std::nullopt;
                return intervalHull(*a, *b);
            }
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(e);
                if (!a.target || !a.value ||
                    a.target->kind != NodeKind::Identifier) {
                    return std::nullopt;
                }
                if (a.op == AssignOp::Assign) return rangeOf(*a.value);
                if (a.op != AssignOp::Add && a.op != AssignOp::Subtract &&
                    a.op != AssignOp::Multiply) {
                    return std::nullopt;
                }
                const OptInterval cur = rangeOf(*a.target);
                const OptInterval rhs = rangeOf(*a.value);
                if (!cur || !rhs) return std::nullopt;
                if (a.op == AssignOp::Add) return intervalAdd(*cur, *rhs);
                if (a.op == AssignOp::Subtract) return intervalSub(*cur, *rhs);
                return intervalMul(*cur, *rhs);
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(e);
                if (!u.operand) return std::nullopt;
                const OptInterval cur = rangeOf(*u.operand);
                if (!cur) return std::nullopt;
                // Postfix yields the OLD value (unshifted interval);
                // prefix yields the new one. Returning the shifted range
                // for postfix would mis-range `arr.push(i--)` by one.
                if (!u.prefix) return cur;
                return intervalShift(
                    *cur, u.op == UpdateOp::Increment ? __int128(1) : __int128(-1));
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(e);
                const Expr* arg = nullptr;
                if (!isParseToCall(c, arg)) return std::nullopt;
                const Type target = effectiveType(c).literalBaseType();
                if (target.kind == TypeKind::Native && target.name == "u8") {
                    return Interval{0, 255};
                }
                if (target.kind == TypeKind::Number ||
                    target.kind == TypeKind::Native) {
                    return rangeOf(*arg);
                }
                return std::nullopt;
            }
            case NodeKind::AsExpr: {
                const auto& a = static_cast<const AsExpr&>(e);
                if (!a.expression) return std::nullopt;
                if (a.isConst || !a.type) return rangeOf(*a.expression);
                const auto target = typeOfNode(*a.type);
                if (!target) return std::nullopt;
                const Type base = target->literalBaseType();
                if (base.kind == TypeKind::Native && base.name == "u8") {
                    return Interval{0, 255};
                }
                if (base.kind == TypeKind::Number ||
                    base.kind == TypeKind::Native) {
                    return rangeOf(*a.expression);
                }
                return std::nullopt;
            }
            case NodeKind::NonNullExpr: {
                const auto& n = static_cast<const NonNullExpr&>(e);
                return n.expression ? rangeOf(*n.expression) : std::nullopt;
            }
            default:
                return std::nullopt;
        }
    };

    integralKnown = [&](const Expr& e) -> bool {
        if (rangeOf(e)) return true;
        switch (e.kind) {
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(e);
                return u.operand &&
                       (u.op == UnaryOp::Negate || u.op == UnaryOp::Plus) &&
                       integralKnown(*u.operand);
            }
            case NodeKind::BinaryExpr: {
                const auto& b = static_cast<const BinaryExpr&>(e);
                if (!b.left || !b.right) return false;
                if (b.op != BinaryOp::Add && b.op != BinaryOp::Subtract &&
                    b.op != BinaryOp::Multiply && b.op != BinaryOp::Modulo) {
                    return false;
                }
                return integralKnown(*b.left) && integralKnown(*b.right);
            }
            case NodeKind::LogicalExpr: {
                const auto& l = static_cast<const LogicalExpr&>(e);
                return l.left && l.right && integralKnown(*l.left) &&
                       integralKnown(*l.right);
            }
            case NodeKind::ConditionalExpr: {
                const auto& c = static_cast<const ConditionalExpr&>(e);
                return c.whenTrue && c.whenFalse && integralKnown(*c.whenTrue) &&
                       integralKnown(*c.whenFalse);
            }
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(e);
                if (!a.target || !a.value ||
                    a.target->kind != NodeKind::Identifier) {
                    return false;
                }
                if (a.op == AssignOp::Assign) return integralKnown(*a.value);
                if (a.op != AssignOp::Add && a.op != AssignOp::Subtract &&
                    a.op != AssignOp::Multiply && a.op != AssignOp::Modulo) {
                    return false;
                }
                return integralKnown(*a.target) && integralKnown(*a.value);
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(e);
                return u.operand && integralKnown(*u.operand);
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(e);
                const Expr* arg = nullptr;
                if (!isParseToCall(c, arg)) return false;
                const Type target = effectiveType(c).literalBaseType();
                const NativeTypeInfo* row =
                    target.kind == TypeKind::Native ? nativeById(target.name)
                                                    : nullptr;
                return row != nullptr && row->cls == NativeClass::Integer;
            }
            case NodeKind::AsExpr: {
                const auto& a = static_cast<const AsExpr&>(e);
                if (!a.expression) return false;
                if (a.isConst || !a.type) return integralKnown(*a.expression);
                const auto target = typeOfNode(*a.type);
                if (!target) return false;
                const Type base = target->literalBaseType();
                if (base.kind == TypeKind::Native) {
                    const NativeTypeInfo* row = nativeById(base.name);
                    if (row != nullptr && row->cls == NativeClass::Integer) {
                        return true;
                    }
                    return integralKnown(*a.expression);
                }
                return base.kind == TypeKind::Number &&
                       integralKnown(*a.expression);
            }
            case NodeKind::NonNullExpr: {
                const auto& n = static_cast<const NonNullExpr&>(e);
                return n.expression && integralKnown(*n.expression);
            }
            default:
                return false;
        }
    };

    // Nonnegativity of scalar bindings, by least fixpoint: a binding is
    // added only when its initializer and every write are verified
    // nonneg under the set built so far, so every insertion is sound
    // at any iteration. Self-preserving recurrences the least fixpoint
    // cannot reach (`x += 1`) are left to the counter rule / ranges.
    std::unordered_set<std::uint32_t> nonnegCanons;

    nonnegOf = [&](const Expr& e) -> bool {
        if (const OptInterval r = rangeOf(e)) return r->lo >= 0;
        switch (e.kind) {
            case NodeKind::NumberLiteral:
                return static_cast<const NumberLiteral&>(e).value >= 0.0;
            case NodeKind::Identifier: {
                const auto& id = static_cast<const Identifier&>(e);
                const std::uint32_t canon = canonOfId(id);
                return canon != 0 && nonnegCanons.count(canon) != 0;
            }
            case NodeKind::UnaryExpr: {
                const auto& u = static_cast<const UnaryExpr&>(e);
                return u.operand && u.op == UnaryOp::Plus &&
                       nonnegOf(*u.operand);
            }
            case NodeKind::BinaryExpr: {
                const auto& b = static_cast<const BinaryExpr&>(e);
                if (!b.left || !b.right) return false;
                if (b.op == BinaryOp::Add) {
                    return nonnegOf(*b.left) && nonnegOf(*b.right);
                }
                if (b.op == BinaryOp::Multiply) {
                    const OptInterval l = rangeOf(*b.left);
                    const OptInterval r = rangeOf(*b.right);
                    if (l && r) {
                        if (const OptInterval m = intervalMul(*l, *r)) {
                            return m->lo >= 0;
                        }
                    }
                    return nonnegOf(*b.left) && nonnegOf(*b.right);
                }
                if (b.op == BinaryOp::Modulo) {
                    return nonnegOf(*b.left) && integralKnown(*b.left);
                }
                return false;
            }
            case NodeKind::LogicalExpr: {
                const auto& l = static_cast<const LogicalExpr&>(e);
                return l.left && l.right && nonnegOf(*l.left) &&
                       nonnegOf(*l.right);
            }
            case NodeKind::ConditionalExpr: {
                const auto& c = static_cast<const ConditionalExpr&>(e);
                return c.whenTrue && c.whenFalse && nonnegOf(*c.whenTrue) &&
                       nonnegOf(*c.whenFalse);
            }
            case NodeKind::AssignmentExpr: {
                const auto& a = static_cast<const AssignmentExpr&>(e);
                return a.target && a.value &&
                       a.target->kind == NodeKind::Identifier &&
                       a.op == AssignOp::Assign && nonnegOf(*a.value);
            }
            case NodeKind::UpdateExpr: {
                const auto& u = static_cast<const UpdateExpr&>(e);
                return u.operand && u.op == UpdateOp::Increment &&
                       nonnegOf(*u.operand);
            }
            case NodeKind::CallExpr: {
                const auto& c = static_cast<const CallExpr&>(e);
                const Expr* arg = nullptr;
                if (!isParseToCall(c, arg)) return false;
                const Type target = effectiveType(c).literalBaseType();
                if (target.kind == TypeKind::Native) {
                    const NativeTypeInfo* row = nativeById(target.name);
                    if (row != nullptr && row->cls == NativeClass::Integer &&
                        !row->isSigned) {
                        return true;
                    }
                }
                if ((target.kind == TypeKind::Number ||
                     target.kind == TypeKind::Native) &&
                    nonnegOf(*arg)) {
                    const Type argType =
                        effectiveType(*arg).literalBaseType();
                    return argType.kind == TypeKind::Number ||
                           argType.kind == TypeKind::Native;
                }
                return false;
            }
            case NodeKind::AsExpr: {
                const auto& a = static_cast<const AsExpr&>(e);
                if (!a.expression) return false;
                if (a.type && !a.isConst) {
                    if (const auto target = typeOfNode(*a.type)) {
                        const Type base = target->literalBaseType();
                        if (base.kind == TypeKind::Native) {
                            const NativeTypeInfo* row = nativeById(base.name);
                            if (row != nullptr &&
                                row->cls == NativeClass::Integer &&
                                !row->isSigned) {
                                return true;
                            }
                        }
                    }
                }
                return nonnegOf(*a.expression);
            }
            case NodeKind::NonNullExpr: {
                const auto& n = static_cast<const NonNullExpr&>(e);
                return n.expression && nonnegOf(*n.expression);
            }
            default:
                return false;
        }
    };

    const auto scalarEligible = [&](std::uint32_t canon) {
        const auto dit = facts.decls.find(canon);
        if (dit == facts.decls.end() || !dit->second.plainId ||
            dit->second.d == nullptr || !dit->second.d->init) {
            return false;
        }
        if (facts.unresolvedNames.count(dit->second.name) != 0) return false;
        const auto fit = byCanon.find(canon);
        return fit == byCanon.end() || !fit->second.scalarDisqualified;
    };

    // A scalar passed directly as a call argument could be written
    // through a `ref` parameter this walk cannot see (the callee may be
    // a method, a function value or an import). Disqualify every such
    // binding except by-value sites the proof can name: `parseTo`,
    // builtin `Math.*`, pushes on array receivers, builtin globals, and
    // plain functions whose sema summary proves no `ref` parameter.
    // (FunctionInfo carries no ref flag; resolve the declaration by
    // binding id and inspect its parameter list directly.)
    std::unordered_map<std::uint32_t, const FunctionDeclaration*>
        fnDeclsById;
    for (const auto& stmtPtr : program.body) {
        if (stmtPtr && stmtPtr->kind == NodeKind::FunctionDeclaration) {
            const auto& fn =
                static_cast<const FunctionDeclaration&>(*stmtPtr);
            fnDeclsById.emplace(fn.nodeId, &fn);
        }
    }
    for (auto& [canon, cf] : byCanon) {
        (void)canon;
        if (cf.scalarDisqualified) continue;
        for (const ArgSite& site : cf.argSites) {
            bool allowed = false;
            if (!site.spread && !site.isNew && site.call != nullptr &&
                !site.call->optional) {
                const CallExpr& call = *site.call;
                const Expr* parseArg = nullptr;
                if (isParseToCall(call, parseArg)) {
                    allowed = true;
                } else if (call.callee &&
                           call.callee->kind == NodeKind::MemberExpr) {
                    const auto& m = static_cast<const MemberExpr&>(*call.callee);
                    if (!m.optional && m.object &&
                        m.object->kind == NodeKind::Identifier) {
                        const auto& recv =
                            static_cast<const Identifier&>(*m.object);
                        if (m.property == "push") {
                            const std::uint32_t rc = canonOfId(recv);
                            std::optional<Type> rt;
                            if (rc != 0) rt = declaredTypeOf(rc);
                            if (!rt) rt = effectiveType(recv);
                            allowed = rt && rt->literalBaseType().kind ==
                                              TypeKind::Array;
                        } else if (recv.name == "Math" &&
                                   sema_.resolvedBindings.count(recv.nodeId) ==
                                       0) {
                            allowed = true;
                        }
                    }
                } else if (call.callee &&
                           call.callee->kind == NodeKind::Identifier) {
                    const auto& callee =
                        static_cast<const Identifier&>(*call.callee);
                    const auto rit =
                        sema_.resolvedBindings.find(callee.nodeId);
                    if (rit == sema_.resolvedBindings.end()) {
                        allowed = true;  // builtin global, by value
                    } else if (facts.decls.count(rit->second) == 0 &&
                               facts.paramRaws.count(rit->second) == 0) {
                        const auto fit = sema_.functions.find(rit->second);
                        const auto dit = fnDeclsById.find(rit->second);
                        allowed = fit != sema_.functions.end() &&
                                  dit != fnDeclsById.end() &&
                                  std::none_of(
                                      dit->second->params.begin(),
                                      dit->second->params.end(),
                                      [](const ParameterPtr& p) {
                                          return p && p->isRef;
                                      });
                    }
                }
            }
            if (!allowed) {
                cf.scalarDisqualified = true;
                break;
            }
        }
    }

    // Whole-life range fixpoint over scalar declarators: the range of a
    // binding is the hull of its initializer and every write value.
    // Seeded from initializer ranges, iterated to a fixpoint; if the
    // iteration cap is hit (an unbounded recurrence), the bindings
    // that changed last plus their dependents are discarded.
    {
        for (const std::uint32_t canon : facts.declOrder) {
            if (!scalarEligible(canon)) continue;
            const auto& d = *facts.decls.at(canon).d;
            if (const OptInterval seed = rangeOf(*d.init)) {
                ranges.emplace(canon, *seed);
            }
        }
        const auto contributionOf = [&](std::uint32_t canon) -> OptInterval {
            const auto& d = *facts.decls.at(canon).d;
            OptInterval hull = rangeOf(*d.init);
            if (!hull) return std::nullopt;
            const auto fit = byCanon.find(canon);
            if (fit == byCanon.end()) return hull;
            for (const ScalarWrite& w : fit->second.scalarWrites) {
                OptInterval wr;
                if (w.isUpdate) {
                    const auto cur = ranges.find(canon);
                    if (cur == ranges.end()) return std::nullopt;
                    wr = intervalShift(cur->second,
                                       w.inc ? __int128(1) : __int128(-1));
                } else if (!w.value) {
                    return std::nullopt;
                } else if (w.op == AssignOp::Assign) {
                    wr = rangeOf(*w.value);
                } else {
                    const auto cur = ranges.find(canon);
                    const OptInterval rhs = rangeOf(*w.value);
                    if (cur == ranges.end() || !rhs) return std::nullopt;
                    if (w.op == AssignOp::Add) {
                        wr = intervalAdd(cur->second, *rhs);
                    } else if (w.op == AssignOp::Subtract) {
                        wr = intervalSub(cur->second, *rhs);
                    } else {
                        wr = intervalMul(cur->second, *rhs);
                    }
                }
                if (!wr) return std::nullopt;
                hull = intervalHull(*hull, *wr);
            }
            return hull;
        };

        const std::size_t maxScans = 2 * facts.declOrder.size() + 16;
        std::unordered_set<std::uint32_t> changedLast;
        bool stable = false;
        for (std::size_t scan = 0; scan < maxScans; ++scan) {
            std::unordered_set<std::uint32_t> changed;
            for (const std::uint32_t canon : facts.declOrder) {
                if (!scalarEligible(canon)) continue;
                const OptInterval next = contributionOf(canon);
                const auto it = ranges.find(canon);
                if (next) {
                    if (it == ranges.end() || !(it->second == *next)) {
                        ranges[canon] = *next;
                        changed.insert(canon);
                    }
                } else if (it != ranges.end()) {
                    ranges.erase(it);
                    changed.insert(canon);
                }
            }
            changedLast = changed;
            if (changed.empty()) {
                stable = true;
                break;
            }
        }
        if (!stable) {
            std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>>
                dependents;
            for (const auto& [target, refs] : deps) {
                for (const std::uint32_t ref : refs) {
                    dependents[ref].insert(target);
                }
            }
            std::vector<std::uint32_t> worklist(changedLast.begin(),
                                                changedLast.end());
            std::unordered_set<std::uint32_t> unproven = changedLast;
            while (!worklist.empty()) {
                const std::uint32_t current = worklist.back();
                worklist.pop_back();
                for (const std::uint32_t dep : dependents[current]) {
                    if (unproven.insert(dep).second) worklist.push_back(dep);
                }
            }
            for (const std::uint32_t canon : unproven) ranges.erase(canon);
        }
    }

    const auto runNonnegFixpoint = [&]() {
        const std::size_t maxScans = facts.declOrder.size() + 2;
        for (std::size_t scan = 0; scan < maxScans; ++scan) {
            bool progress = false;
            for (const std::uint32_t canon : facts.declOrder) {
                if (!scalarEligible(canon) ||
                    nonnegCanons.count(canon) != 0) {
                    continue;
                }
                const auto& d = *facts.decls.at(canon).d;
                if (!nonnegOf(*d.init)) continue;
                bool ok = true;
                const auto fit = byCanon.find(canon);
                if (fit != byCanon.end()) {
                    for (const ScalarWrite& w : fit->second.scalarWrites) {
                        if (w.isUpdate) {
                            if (!w.inc) {
                                const auto cur = ranges.find(canon);
                                if (cur == ranges.end() || cur->second.lo < 1) {
                                    ok = false;
                                }
                            } else if (nonnegCanons.count(canon) == 0) {
                                ok = false;
                            }
                        } else if (!w.value) {
                            ok = false;
                        } else if (w.op == AssignOp::Assign) {
                            ok = ok && nonnegOf(*w.value);
                        } else if (w.op == AssignOp::Add) {
                            ok = ok && nonnegCanons.count(canon) != 0 &&
                                 nonnegOf(*w.value);
                        } else if (w.op == AssignOp::Subtract) {
                            const auto cur = ranges.find(canon);
                            const OptInterval rhs = rangeOf(*w.value);
                            bool sub = false;
                            if (cur != ranges.end() && rhs) {
                                if (const OptInterval diff =
                                        intervalSub(cur->second, *rhs)) {
                                    sub = diff->lo >= 0;
                                }
                            }
                            ok = ok && sub;
                        } else {  // Multiply
                            const auto cur = ranges.find(canon);
                            const OptInterval rhs = rangeOf(*w.value);
                            bool mul = false;
                            if (cur != ranges.end() && rhs) {
                                if (const OptInterval prod =
                                        intervalMul(cur->second, *rhs)) {
                                    mul = prod->lo >= 0;
                                }
                            }
                            ok = ok && (mul || (nonnegCanons.count(canon) != 0 &&
                                                nonnegOf(*w.value)));
                        }
                        if (!ok) break;
                    }
                }
                if (ok) {
                    nonnegCanons.insert(canon);
                    progress = true;
                }
            }
            if (!progress) break;
        }
    };
    runNonnegFixpoint();

    // --- Loop-counter proof ---------------------------------------------------
    // A counter keeps a whole-life range when its initializer is proven,
    // its only writes are unit steps (all in one direction, all inside
    // one `while`/`for` loop at the declaring frame), the loop condition
    // bounds it against a literal/const bound, and it is never passed
    // directly to a call that could write it through a `ref` parameter
    // (only candidate-style pushes on array receivers, `parseTo`, and
    // builtin `Math.*` calls are by-value safe).
    const auto constIntegralOf = [&](std::uint32_t canon) -> std::optional<std::int64_t> {
        const auto it = constValues.find(canon);
        if (it == constValues.end()) return std::nullopt;
        const auto v = integralDouble(it->second);
        if (!v || *v < static_cast<__int128>(std::numeric_limits<std::int64_t>::min()) ||
            *v > static_cast<__int128>(std::numeric_limits<std::int64_t>::max())) {
            return std::nullopt;
        }
        return static_cast<std::int64_t>(*v);
    };

    const auto counterArgSitesOk = [&](std::uint32_t canon) {
        const auto fit = byCanon.find(canon);
        if (fit == byCanon.end()) return true;
        for (const ArgSite& site : fit->second.argSites) {
            if (site.spread || site.isNew || site.call == nullptr) return false;
            const CallExpr& c = *site.call;
            if (c.optional || !c.callee) return false;
            const Expr* arg = nullptr;
            if (isParseToCall(c, arg)) continue;
            if (c.callee->kind != NodeKind::MemberExpr) return false;
            const auto& m = static_cast<const MemberExpr&>(*c.callee);
            if (m.optional || !m.object ||
                m.object->kind != NodeKind::Identifier) {
                return false;
            }
            const auto& recv = static_cast<const Identifier&>(*m.object);
            if (m.property == "push") {
                const std::uint32_t rc = canonOfId(recv);
                std::optional<Type> rt;
                if (rc != 0) rt = declaredTypeOf(rc);
                if (!rt) rt = effectiveType(recv);
                if (rt && rt->literalBaseType().kind == TypeKind::Array) {
                    continue;
                }
                return false;
            }
            if (recv.name == "Math" &&
                canonOfId(recv) == 0 &&
                sema_.resolvedBindings.count(recv.nodeId) == 0) {
                continue;
            }
            return false;
        }
        return true;
    };

    for (std::size_t pass = 0; pass <= facts.declOrder.size(); ++pass) {
        bool progress = false;
        for (const std::uint32_t canon : facts.declOrder) {
            if (ranges.count(canon) != 0 || counterRanges.count(canon) != 0) {
                continue;
            }
            if (!scalarEligible(canon)) continue;
            const DeclRecord& rec = facts.decls.at(canon);
            const auto fit = byCanon.find(canon);
            if (fit == byCanon.end() || fit->second.scalarWrites.size() != 1) {
                continue;  // exactly one step site: two steps in one
                           // iteration would overshoot the bound below
            }
            // The sole write must be a unit step inside one while/for
            // loop, at the declaring frame.
            int direction = 0;
            std::int64_t stepK = 0;
            const Node* stepLoop = nullptr;
            bool ok = true;
            for (const ScalarWrite& w : fit->second.scalarWrites) {
                if (w.frame != rec.frame || w.loop == nullptr ||
                    (stepLoop != nullptr && w.loop != stepLoop)) {
                    ok = false;
                    break;
                }
                int dir = 0;
                std::int64_t k = 0;
                if (w.isUpdate) {
                    dir = w.inc ? 1 : -1;
                    k = 1;
                } else if (w.value != nullptr && w.op == AssignOp::Add) {
                    const auto lit = integralLiteralValue(*w.value);
                    if (!lit || *lit <= 0) { ok = false; break; }
                    dir = 1;
                    k = *lit;
                } else if (w.value != nullptr && w.op == AssignOp::Subtract) {
                    const auto lit = integralLiteralValue(*w.value);
                    if (!lit || *lit <= 0) { ok = false; break; }
                    dir = -1;
                    k = *lit;
                } else if (w.value != nullptr && w.op == AssignOp::Assign &&
                           w.value->kind == NodeKind::BinaryExpr) {
                    const auto& b = static_cast<const BinaryExpr&>(*w.value);
                    if (!b.left || !b.right) { ok = false; break; }
                    const auto resolvesTo = [&](const Expr& e) {
                        return e.kind == NodeKind::Identifier &&
                               canonOfId(static_cast<const Identifier&>(e)) == canon;
                    };
                    if (b.op == BinaryOp::Add && resolvesTo(*b.left)) {
                        const auto lit = integralLiteralValue(*b.right);
                        if (!lit || *lit <= 0) { ok = false; break; }
                        dir = 1;
                        k = *lit;
                    } else if (b.op == BinaryOp::Add && resolvesTo(*b.right)) {
                        const auto lit = integralLiteralValue(*b.left);
                        if (!lit || *lit <= 0) { ok = false; break; }
                        dir = 1;
                        k = *lit;
                    } else if (b.op == BinaryOp::Subtract && resolvesTo(*b.left)) {
                        const auto lit = integralLiteralValue(*b.right);
                        if (!lit || *lit <= 0) { ok = false; break; }
                        dir = -1;
                        k = *lit;
                    } else {
                        ok = false;
                        break;
                    }
                } else {
                    ok = false;
                    break;
                }
                if (direction != 0 && dir != direction) { ok = false; break; }
                direction = dir;
                stepK = k;
                stepLoop = w.loop;
            }
            if (!ok || direction == 0 || stepLoop == nullptr) continue;
            const Expr* condition = nullptr;
            if (stepLoop->kind == NodeKind::WhileStatement) {
                condition = static_cast<const WhileStatement&>(*stepLoop)
                                .condition.get();
            } else if (stepLoop->kind == NodeKind::ForStatement) {
                condition = static_cast<const ForStatement&>(*stepLoop)
                                .condition.get();
            } else {
                continue;  // do-while / for-of / for-in never prove
            }
            if (condition == nullptr ||
                condition->kind != NodeKind::BinaryExpr) {
                continue;
            }
            const auto& cmp = static_cast<const BinaryExpr&>(*condition);
            if (!cmp.left || !cmp.right) continue;
            const auto isCounter = [&](const Expr& e) {
                return e.kind == NodeKind::Identifier &&
                       canonOfId(static_cast<const Identifier&>(e)) == canon;
            };
            const auto boundValue = [&](const Expr& e) -> std::optional<std::int64_t> {
                if (const auto lit = integralLiteralValue(e)) return lit;
                if (e.kind == NodeKind::Identifier) {
                    return constIntegralOf(
                        canonOfId(static_cast<const Identifier&>(e)));
                }
                return std::nullopt;
            };
            std::optional<std::int64_t> bound;
            bool counterIsLeft = true;
            if (isCounter(*cmp.left)) {
                bound = boundValue(*cmp.right);
                counterIsLeft = true;
            } else if (isCounter(*cmp.right)) {
                bound = boundValue(*cmp.left);
                counterIsLeft = false;
            } else {
                continue;
            }
            if (!bound) continue;
            // Normalize to a bound on the counter's pre-step value:
            // up:   c < B (strict) / c <= B (inclusive)
            // down: c > B (strict) / c >= B (inclusive)
            bool strict = false;
            if (direction > 0) {
                // `B > c` / `B >= c` mirror the left forms.
                const BinaryOp op = counterIsLeft ? cmp.op
                    : (cmp.op == BinaryOp::GreaterThan ? BinaryOp::LessThan
                     : cmp.op == BinaryOp::GreaterThanEqual
                         ? BinaryOp::LessThanEqual
                         : cmp.op);
                if (op == BinaryOp::LessThan) strict = true;
                else if (op == BinaryOp::LessThanEqual) strict = false;
                else continue;
            } else {
                const BinaryOp op = counterIsLeft ? cmp.op
                    : (cmp.op == BinaryOp::LessThan ? BinaryOp::GreaterThan
                     : cmp.op == BinaryOp::LessThanEqual
                         ? BinaryOp::GreaterThanEqual
                         : cmp.op);
                if (op == BinaryOp::GreaterThan) strict = true;
                else if (op == BinaryOp::GreaterThanEqual) strict = false;
                else continue;
            }
            const OptInterval initRange = rangeOf(*rec.d->init);
            if (!initRange) continue;
            if (!counterArgSitesOk(canon)) continue;
            const __int128 bound128 = static_cast<__int128>(*bound);
            const __int128 k128 = static_cast<__int128>(stepK);
            Interval counterInterval;
            if (direction > 0) {
                const __int128 limit = strict ? bound128 - 1 + k128
                                              : bound128 + k128;
                if (limit > 255 || initRange->lo < 0 || initRange->hi > limit) {
                    continue;
                }
                counterInterval = Interval{initRange->lo, limit};
            } else {
                const __int128 floorValue = strict ? bound128 + 1 - k128
                                                   : bound128 - k128;
                if (floorValue < 0 || initRange->hi > 255 ||
                    initRange->lo < floorValue) {
                    continue;
                }
                counterInterval = Interval{floorValue, initRange->hi};
            }
            counterRanges.emplace(canon, counterInterval);
            progress = true;
        }
        if (!progress) break;
    }
    runNonnegFixpoint();

    const auto provenU8 = [&rangeOf](const Expr& e) {
        const OptInterval r = rangeOf(e);
        return r && r->lo >= 0 && r->hi <= 255;
    };

    // --- Candidate evaluation -------------------------------------------------
    for (const std::uint32_t canon : facts.declOrder) {
        const DeclRecord& rec = facts.decls.at(canon);
        if (!rec.plainId || rec.d == nullptr || !rec.d->init) continue;
        if (facts.unresolvedNames.count(rec.name) != 0) continue;
        if (rec.exportedDirect || facts.exportedNames.count(rec.name) != 0) {
            continue;
        }
        const std::optional<Type> resolved = resolvedBindingType(*rec.d);
        if (!resolved || resolved->kind != TypeKind::Array ||
            resolved->parts.size() != 1) {
            continue;
        }
        const Type elem = resolved->parts.front();
        const bool elemOk =
            elem.kind == TypeKind::Number ||
            (elem.kind == TypeKind::Native && elem.name == "i64");
        if (!elemOk) continue;
        if (rec.d->type) {
            const auto announced = typeOfNode(*rec.d->type);
            if (!announced || !(*announced == Type::array(elem))) continue;
        }
        // Initializer form.
        bool initOk = false;
        const Expr& init = *rec.d->init;
        if (init.kind == NodeKind::ArrayLiteral) {
            initOk = true;
            for (const auto& el : static_cast<const ArrayLiteral&>(init).elements) {
                if (!el) continue;  // a hole default-fills zero
                if (el->kind == NodeKind::SpreadElement || !provenU8(*el)) {
                    initOk = false;
                    break;
                }
            }
        } else if (const ExprList* args = arrayCtorArgs(init)) {
            initOk = true;
            if (args->size() == 1 && args->front() &&
                args->front()->kind != NodeKind::SpreadElement) {
                const Type argType =
                    effectiveType(*args->front()).literalBaseType();
                const bool numeric =
                    argType.kind == TypeKind::Number ||
                    (argType.kind == TypeKind::Native &&
                     isNativeInteger(argType));
                initOk = numeric;
            } else {
                for (const auto& arg : *args) {
                    if (!arg || arg->kind == NodeKind::SpreadElement ||
                        !provenU8(*arg)) {
                        initOk = false;
                        break;
                    }
                }
            }
        }
        if (!initOk) continue;
        const auto fit = byCanon.find(canon);
        if (fit != byCanon.end()) {
            const CanonFacts& cf = fit->second;
            if (cf.bad || cf.bindingWritten) continue;
            if (cf.maxDepth >= 0 &&
                (cf.minDepth != rec.frame || cf.maxDepth != rec.frame)) {
                continue;
            }
            bool valuesOk = true;
            for (const Expr* value : cf.elemWrites) {
                if (value == nullptr || !provenU8(*value)) {
                    valuesOk = false;
                    break;
                }
            }
            if (valuesOk) {
                for (const Expr* value : cf.pushes) {
                    if (value == nullptr || !provenU8(*value)) {
                        valuesOk = false;
                        break;
                    }
                }
            }
            if (!valuesOk) continue;
        }
        narrowU8ArrayDecls_.insert(canon);
    }
}

}  // namespace cp3
