// =============================================================================
// cp3/analysis.hpp - the sema side-table contract (DECISIONS D1, D6, D14).
//
// FROZEN INTERFACE (Beta One, frozen by the contracts pass).
//
// Sema does NOT mutate the AST (see ast.hpp design rules). It publishes every
// result it computes into a `SemaResult`, keyed by `Node::nodeId`:
//   * nodeTypes  - inferred type of an expression / declared type of a binding;
//   * symbols    - the binding table (one entry per declaration site);
//   * functions  - resolved signature of every function-like declaration;
//   * docs       - the doc comment of a declaration (one entry per documented
//                 declaration site).
//
// nodeId contract (D6): ids are 1-based, assigned by the parser in source
// (pre-order) order; `0` means "unassigned". The Program root is numbered too.
// A lookup that misses returns nullptr / a default - never throws.
//
// DELIBERATELY DEFERRED side tables (do not half-implement - leave the room):
//   * classInfo  : resolved class shapes, base types, member tables (M2+).
//   * enumInfo   : enum member values / underlying type (M2+).
//   * genericInst: monomorphisation / type-argument bindings (M2+).
//   * imports    : per-unit import bindings (module resolution lives in
//                  cp3/module.hpp; sema will add a table here when needed).
// When one of these lands it is added as a new member of `SemaResult`, so the
// existing members above never have to change shape.
// =============================================================================
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "cp3/core/source.hpp"
#include "cp3/core/types.hpp"
#include "cp3/core/utility_types.hpp"

namespace cp3 {

// One resolved binding: a `let`/`const`/`var`/parameter, an imported name, or a
// function name. `declNodeId` points at the declaring node so consumers can
// recover the span (and vice versa).
struct SymbolInfo {
    std::string name;
    Type type;
    bool isConst = false;
    bool isFunction = false;
    std::uint32_t declNodeId = 0;
    SourceSpan span{};
};

// One documented parameter: the name as written in the doc comment and the
// text that describes it.
struct DocParam {
    std::string name;
    std::string text;
    std::string type;
};

struct DocTag {
    std::string name;
    std::string text;
    std::string type;
};

// The parsed documentation of one declaration.
//
// A doc comment is pure documentation: it never changes what a program does,
// and a declaration without one simply has no entry in the table below.
struct DocComment {
    std::string summary;           // the free-text description
    std::vector<DocParam> params;  // the `@param` tags, in source order
    std::vector<DocTag> tags;
    SourceSpan source;
    bool deprecated = false;

    bool empty() const noexcept {
        return summary.empty() && params.empty() && tags.empty();
    }
};

// The resolved signature of a function-like declaration (function, arrow,
// method). `returnType` is `void` for a body that yields nothing.
struct FunctionInfo {
    std::string name;
    // The declared type parameters of a generic function (empty for ordinary
    // functions); each entry is a TypeParam whose parts[0], when present, is
    // its resolved constraint. Importers need this to accept explicit
    // type-argument lists at call sites.
    std::vector<Type> typeParams;
    std::vector<Type> paramTypes;
    std::vector<bool> paramOptional;  // parallel to paramTypes
    bool hasRest = false;             // trailing `...rest`
    Type returnType;
    std::uint32_t declNodeId = 0;
};

// Per-parameter effect bits for `FunctionEffects::paramEffects` (v0.4.0):
// what a call through that parameter position may do with the argument.
// Computed interprocedurally by sema (a may-analysis fixpoint over the
// unit's call graph); absence of the bit means "proved not to" only when
// the owning function's summary was computed - see the tables below.
struct ParamEffect {
    static constexpr std::uint32_t kMayEscape = 1u;   // retained/stored/returned/passed onward
    static constexpr std::uint32_t kMayMutate = 2u;   // contents written through the parameter
    static constexpr std::uint32_t kMayReturn = 4u;   // the parameter value itself is returned
};

// The proved effects of one function-like declaration (v0.4.0 purity /
// capture summaries). Sema computes these silently - they never change a
// diagnostic - and publishes them keyed by the declaration's nodeId, the
// same key `functions` uses. A function with no entry was not analysed
// (methods, for example, are excluded: `this` makes their effects depend
// on the receiver, which this per-unit summary does not model).
//
// `pure` means: given equal argument values, repeated calls have no
// observable effect outside the call and return equal results. Purity is
// proved fail-closed: no writes to non-local bindings, no reads of
// mutable state (non-const globals, `ref` parameters, `this`), no calls
// except to callees themselves proved pure (or the small whitelisted
// builtin set documented in sema), no `new`, no `await`, no `throw`, no
// weak handles, and no closure creation. Writes *through* a parameter
// (for example `a[i] = v` for a parameter array) do not by themselves
// defeat purity - they are reported in `paramEffects` instead, because a
// parallel kernel writing its own output array is the motivating case.
// Purity asserts nothing about termination: a diverging pure function
// proves no side effects, it does not prove a result exists. Consumers
// that cache results (memoization) must additionally require
// `!mayMutate/!mayEscape` on every parameter position and scalar
// arguments (`scalarParams`), because a cached return value must not
// alias caller-owned mutable state.
struct FunctionEffects {
    bool pure = false;
    bool mayAllocate = false;
    bool mayTrap = false;       // div/mod by an unproved divisor, index/member reads, `!`
    bool mayThrow = false;      // an explicit `throw` statement is present
    bool readsMutableState = false;  // reads a non-const global / `ref` param / `this`
    bool isAsync = false;
    bool hasRefParam = false;
    bool scalarParams = false;  // every parameter type is a scalar value type
    // Parallel to the function's `FunctionInfo::paramTypes` when that entry
    // exists; empty when sema could not line the two up (fail-closed).
    std::vector<std::uint32_t> paramEffects;
    // NodeIds of unit-local callees this function calls directly (the call
    // graph edge set behind the summaries above).
    std::vector<std::uint32_t> callees;
};

// A module-level `const` binding whose initializer sema folded to a scalar
// constant at compile time (v0.4.0 static-initialization classification).
// Scalars have no observable identity, so precomputing their storage
// cannot change program behaviour; the classification is per-unit and
// follows source order, so a chain may only reference an earlier binding.
struct StaticInitializerInfo {
    enum class Kind { Number, String, Boolean, Null, Undefined };
    Kind kind = Kind::Number;
    double numberValue = 0.0;
    std::string stringValue;
    bool boolValue = false;
};

// The compile-time classification of one regex literal (v0.4.0).
// `LiteralOnly` patterns match their `literalText` exactly preceded/followed
// by anything (no anchors implied), `Simple` patterns passed a conservative
// structural scan (balanced groups/classes, valid quantifier targets, no
// backreferences, lookaround or named groups), `Complex` patterns are
// valid-looking but were not structurally proved, and `Invalid` patterns
// failed the structural scan. Classification is silent: sema reports no
// new diagnostic for these forms, so runtime behaviour for `Complex` and
// `Invalid` literals is exactly what it was before.
struct RegexLiteralInfo {
    enum class Form { LiteralOnly, Simple, Complex, Invalid };
    Form form = Form::Complex;
    std::string pattern;
    std::string flags;
    // Decoded literal text when `form == Form::LiteralOnly`.
    std::string literalText;
    bool global = false;
    bool ignoreCase = false;
    bool multiline = false;
    bool dotAll = false;
    bool unicode = false;
    bool sticky = false;
};

// One proved devirtualizable method call (v0.4.0 closed-world support):
// the receiver is a fresh `new C(...)`, so its dynamic type is exactly the
// class the override scan resolved the member against - no subclass
// instance can be hiding behind the receiver expression.
struct DevirtualizedCallInfo {
    std::string className;
    std::string methodName;
    std::uint32_t methodDeclNodeId = 0;  // the MethodDeclaration that runs
    std::uint32_t ownerDeclNodeId = 0;   // the class declaring that method
    bool genericReceiver = false;
};

// Everything sema learned about one Program, keyed by nodeId (D6).
struct SemaResult {
    std::unordered_map<std::uint32_t, Type> nodeTypes;
    // Resolved declaration node for each identifier use. Consumers such as
    // escape analysis must distinguish shadowed names with the same spelling.
    std::unordered_map<std::uint32_t, std::uint32_t> resolvedBindings;
    // Runtime registration for async jobs. Keys are call sites, then visible
    // array names. true reserves exclusive access. A guard on a mutation uses
    // the receiver node so evaluation order and the target's identity agree.
    std::unordered_map<std::uint32_t, std::map<std::string, bool>> parallelCaptures;
    std::unordered_set<std::uint32_t> parallelCheckedWrites;
    // Reply sites dominated by a single pending request or a fresh !settled test.
    std::unordered_set<std::uint32_t> safeWorkerReplies;
    std::unordered_map<std::uint32_t, std::vector<Type>> nativeTemplateArguments;
    std::unordered_map<std::uint32_t, SymbolInfo> symbols;
    std::unordered_map<std::uint32_t, FunctionInfo> functions;

    // The documentation attached to a declaration, keyed by the declaration's
    // nodeId - the same key the symbol table uses, so an editor can look the
    // documentation up by symbol. A declaration without a doc comment has no
    // entry (the table is empty for a program that documents nothing).
    std::unordered_map<std::uint32_t, DocComment> docs;

    // True when sema completed with no error/fatal diagnostic (matches the
    // bool returned by SemanticAnalyzer::analyze).
    bool ok = false;

    // D79: the unit calls `createServer({ threads })` with a thread count that
    // is not the literal 1, so codegen must make module-level bindings
    // thread-local and replay their runtime initializers on every loop thread.
    // False for every unit without the option, which keeps today's lowering.
    bool networkScaleMode = false;

    // Stage 1 of automatic cycle handling: class names whose field types can
    // reach themselves through class-typed fields (arrays, Map/Set values,
    // unions and closures included; unknown edges count as cycle-capable).
    std::vector<std::string> cycleCapableClasses;

    // The whole-program reference graph behind the automatic cycle collector:
    // the cycle-capable verdict per class, keyed by the class declaration's
    // node id (the same id the symbol table uses). A class that is not in the
    // table is acyclic: plain refcounting, zero collector cost.
    std::unordered_map<std::uint32_t, bool> cycleCapable;

    // The collector-eligible verdict per class: the cycle-capable classes
    // whose every strong edge is a walkable handle to another eligible
    // class. Only such a class can be reclaimed by the trial-deletion
    // collector; the others keep the manual `weak` requirement.
    std::unordered_map<std::uint32_t, bool> cycleEligible;
    // The class names the collector can reclaim, sorted.
    std::vector<std::string> collectorEligibleClasses;

    // One entry per cycle-capable strongly connected component: the classes
    // in it and the concrete field paths that form the cycle. Reported by
    // `cp3 check --report`.
    struct CycleComponentInfo {
        std::vector<std::string> classes;  // sorted class names
        std::vector<std::string> paths;    // the concrete field paths
        bool hasOpaque = false;            // the component reaches the sink
    };
    std::vector<CycleComponentInfo> cycleComponents;

    // The classes that are acyclic (zero collector cost), sorted.
    std::vector<std::string> acyclicClasses;

    // Shared store/escape-site pass (automatic cycle handling): one string
    // per strong field whose type references a cycle-capable class, e.g.
    // "Node.next : Node | null (weak: no)". Consumed by `cp3 check --report`
    // together with cycleCapableClasses to compute the manual-weak share.
    std::vector<std::string> cycleEscapeSites;

    // Stage 3 of automatic cycle handling: one entry per cycle group (the
    // strongly-connected component of cycleCapableClasses, incl. singleton
    // self-loops), with the region/group-counting verdict. Structured form
    // for a future codegen consumer; the two string views below carry the
    // same verdict for `cp3 check --report`.
    struct CycleGroupInfo {
        std::vector<std::string> classes;  // sorted group members
        bool hasWeakEdge = false;          // user already broke the cycle
        bool regionEligible = false;       // bump-arena candidate (see below)
        std::string regionKind;            // "none" | "bump-arena-candidate"
        std::string regionReason;          // why eligible / fail-closed reason
        bool groupCountEligible = false;   // per-group refcount elision
        std::string countReason;           // why eligible / fail-closed reason
        int strongInternalEdges = 0;       // elided retain/release pairs
        int weakInternalEdges = 0;
        int externalStrongEdges = 0;       // strong edges leaving the group
        int unknownRefs = 0;               // opaque unknown-typed fields
    };
    std::vector<CycleGroupInfo> cycleGroups;

    // One human-readable line per group with regionKind != "none", e.g.
    // "BST : bump-arena-candidate (closed group, short-lived candidate)".
    std::vector<std::string> cycleRegions;

    // One human-readable line per group, e.g.
    // "A,B : group-count eligible (2 internal edges elided)".
    std::vector<std::string> cycleGroupCounts;

    // The resolved values (and numeric reverse map) of every enum
    // declaration of this unit, keyed by the declaration's nodeId. This is
    // the formerly deferred `enumInfo` table: sema fills it for regular and
    // `const enum` declarations alike, and codegen inlines `const enum`
    // member accesses from it (a `const enum` emits no runtime object, so
    // there is no runtime metadata - only this compile-time table).
    std::unordered_map<std::uint32_t, ConstEnumInfo> constEnums;

    // v0.4.0 proof side tables (all silent: publishing them never changes
    // a diagnostic, a span, or emitted code by itself; consumers in
    // codegen decide whether to act).
    //   * functionEffects - per-declaration purity/capture summaries;
    //   * staticInitializers - folded scalar module-level `const` values,
    //     keyed by the declarator's nodeId;
    //   * regexLiterals - per-literal compile-time classification, keyed
    //     by the RegExpLiteral's nodeId;
    //   * devirtualizedCalls - proved-concrete method calls, keyed by the
    //     CallExpr's nodeId.
    std::unordered_map<std::uint32_t, FunctionEffects> functionEffects;
    std::unordered_map<std::uint32_t, StaticInitializerInfo> staticInitializers;
    std::unordered_map<std::uint32_t, RegexLiteralInfo> regexLiterals;
    std::unordered_map<std::uint32_t, DevirtualizedCallInfo> devirtualizedCalls;

    const FunctionEffects* effectsOf(std::uint32_t nodeId) const {
        const auto it = functionEffects.find(nodeId);
        return it == functionEffects.end() ? nullptr : &it->second;
    }

    // The inferred type of `nodeId`, or nullptr when there is none.
    const Type* typeOf(std::uint32_t nodeId) const {
        const auto it = nodeTypes.find(nodeId);
        return it == nodeTypes.end() ? nullptr : &it->second;
    }

    void clear() {
        nodeTypes.clear();
        resolvedBindings.clear();
        parallelCaptures.clear();
        parallelCheckedWrites.clear();
        safeWorkerReplies.clear();
        nativeTemplateArguments.clear();
        symbols.clear();
        functions.clear();
        docs.clear();
        constEnums.clear();
        cycleCapableClasses.clear();
        cycleCapable.clear();
        cycleEligible.clear();
        collectorEligibleClasses.clear();
        cycleComponents.clear();
        acyclicClasses.clear();
        cycleEscapeSites.clear();
        cycleGroups.clear();
        cycleRegions.clear();
        cycleGroupCounts.clear();
        functionEffects.clear();
        staticInitializers.clear();
        regexLiterals.clear();
        devirtualizedCalls.clear();
        ok = false;
        networkScaleMode = false;
    }
};

}  // namespace cp3
