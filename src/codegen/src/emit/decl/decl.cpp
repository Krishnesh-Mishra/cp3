// =============================================================================
// src/codegen/src/emit/decl.cpp - codegen declaration/definition lowering
// (STYLE.md §8).
//
// Top-level dispatch, exported declarations, and function emission: forward
// declarations + definitions (default arguments live on the forward declaration
// only) and the definition body. A provably pure small leaf body additionally
// carries the always-inline hint on its definition only (AlwaysInlineLeafScan
// below), and a provably effect-free, non-trapping leaf body carries the pure
// hint there too (the same scan in pure mode - see addFunction). Parameter
// spelling and return-type resolution
// live in emit/patterns.cpp and this unit; `async function` bodies lower to C++20
// coroutines whose promise type is the runtime's `Promise<T>` (spec §14).
// A form with no C++ spelling is a hard type error, never a skipped program.
// =============================================================================
#include "detail/generator/generator.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "detail/class/structural_walk.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/family.h"
#include "detail/generator/mangle.h"
#include "detail/expr/pattern_emitter.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

using namespace detail;

namespace {

// A tuple's C++ spelling when every element has one. `classify` spells only
// all-primitive tuples; a tuple holding a record or class handle is still a
// value `std::tuple` can carry, so the declaration/signature sites use this
// wider form directly.
std::optional<std::string> tupleSpelling(const Type& t) {
    std::string cpp;
    if (!isTupleType(t) || !tupleCpp(t, cpp)) return std::nullopt;
    return cpp;
}

// The element shapes `arrayRefDeclText` may bind by reference: the scalars,
// a nested array (`Array<E>`), and a counted class handle. The spelling
// prefix is checked because Shape::ClassRef also covers native raw-pointer
// handles (`T*`); only the counted spellings qualify. Mirrors the proof-side
// gate in support/core/array_refs.cpp.
bool admissibleArrayRefElement(const CppInfo& ec) {
    if (ec.shape == Shape::Number || ec.shape == Shape::String ||
        ec.shape == Shape::Bool || ec.shape == Shape::Enum ||
        ec.shape == Shape::Array) {
        return true;
    }
    if (ec.shape != Shape::ClassRef) return false;
    return ec.cpp.rfind("::cp3::runtime::Ref<", 0) == 0 ||
           ec.cpp.rfind("::cp3::runtime::LocalRef<", 0) == 0 ||
           ec.cpp.rfind("::cp3::runtime::CycleRef<", 0) == 0;
}

// The generated-code spelling of the always-inline hint on a qualifying
// definition (see addFunction): no CP3_ALWAYS_INLINE exists in the runtime
// headers (only CP3_NOINLINE in cp3/core/arith.hpp and the third-party
// JKJ_FORCEINLINE / RIGTORP_SPSCQUEUE_INLINE macros), so the definition
// stream carries this guarded block once per TU - the same guard order as
// CP3_NOINLINE (`_MSC_VER` first, then clang/GNU, then plain `inline`).
// kAlwaysInlineMacroLine is one line of the block verbatim; searching the
// accumulated defs for it finds the block on later functions (generated
// string literals escape newlines, so a cp3 string in a body cannot forge
// the marker line).
constexpr const char* kAlwaysInlineMacroLine =
    "#define CP3_ALWAYS_INLINE __attribute__((always_inline)) inline\n";
constexpr const char* kAlwaysInlineMacroBlock =
    "#ifndef CP3_ALWAYS_INLINE\n"
    "#if defined(_MSC_VER)\n"
    "#define CP3_ALWAYS_INLINE __forceinline\n"
    "#elif defined(__clang__) || defined(__GNUC__)\n"
    "#define CP3_ALWAYS_INLINE __attribute__((always_inline)) inline\n"
    "#else\n"
    "#define CP3_ALWAYS_INLINE inline\n"
    "#endif\n"
    "#endif  // CP3_ALWAYS_INLINE\n";

// The generated-code spelling of the pure hint on a qualifying definition
// (see addFunction): no CP3_PURE exists in the runtime headers, so the
// definition stream carries this guarded block once per TU, with the same
// `_MSC_VER`-first guard order as CP3_ALWAYS_INLINE above. MSVC has no pure
// function declaration specifier, so the hint is empty there (the attribute
// is an optimization hint only, never a semantics carrier). The marker line
// is searched for in the accumulated defs exactly as for always-inline.
constexpr const char* kPureMacroLine =
    "#define CP3_PURE __attribute__((pure))\n";
constexpr const char* kPureMacroBlock =
    "#ifndef CP3_PURE\n"
    "#if defined(_MSC_VER)\n"
    "#define CP3_PURE\n"
    "#elif defined(__clang__) || defined(__GNUC__)\n"
    "#define CP3_PURE __attribute__((pure))\n"
    "#else\n"
    "#define CP3_PURE\n"
    "#endif\n"
    "#endif  // CP3_PURE\n";

// Size caps for the always-inline hint: inlining is unobservable except for
// code size, and every admitted call site would carry a copy of the body, so
// only bodies that are small by construction qualify. The node cap is the
// finer-bounded proxy (a handful of large expressions counts here even when
// the statement count is tiny); the walk stops at the first cap breach.
constexpr std::size_t kAlwaysInlineMaxParams = 8;
constexpr std::size_t kAlwaysInlineMaxStatements = 12;
constexpr std::size_t kAlwaysInlineMaxNodes = 96;

std::optional<std::uint32_t> alwaysInlineBindingOf(const SemaResult& sema,
                                                   std::uint32_t nodeId) {
    const auto binding = sema.resolvedBindings.find(nodeId);
    if (binding == sema.resolvedBindings.end()) return std::nullopt;
    return binding->second;
}

// Leaf-purity scan for the always-inline hint in addFunction, mirroring
// PureLeafFunctionScan (emit/control/control.cpp, whose anon-namespace scan
// is not callable from here): the body may only read its own parameters,
// its own locals and numeric module consts (immutable, so their values
// cannot change under the call); write only its parameters (never `ref`,
// never with defaults, never rest or destructured) and its locals; touch no
// member or index expression at all except an unbound `Math.*` call root;
// nest no function, arrow, class or enum; and call nothing except unbound
// `Math.*` members and the unshadowed `parseTo` scalar-conversion builtin
// on a single numeric argument (the spectral-norm `A(i, j)` shape:
// `const den = ...; return 1.0 / parseTo<f64>(den)`). Everything else - other
// globals read or written, `this`, member/index reads, spreads, weak
// handles, `throw`, `for-of`/`for-in` and `catch` bindings - rejects, as do
// a `try` statement (an EH region need not force-inline) and any breach of
// the size caps above. Parameter bindings are the `Parameter` node ids and
// local bindings the declarator node ids, the declNodeId scheme sema
// publishes in `resolvedBindings`. Async and generic functions reject up
// front; virtual/override cannot occur (addFunction emits free functions
// only - methods never reach it).
//
// Pure mode (pureMode = true, the CP3_PURE verdict in addFunction) reuses
// this walk without the size caps - purity is a property of the body's
// effects, not its size, and the attribute's value is precisely for leaf
// bodies too large to always-inline - and adds the fail-closed extras a
// wrong pure attribute needs: no loops (termination is unproved, and a
// deletable/hoistable pure call must not silently drop a diverging loop),
// no string/null/regexp/array/object/range literals (allocation or
// non-numeric values), and every read, write and operator operand/result
// typed `number`/`boolean`/`f64` by sema - the spellings whose lowering is
// a direct double/bool operation or a verified-pure runtime helper, with
// no checked-integer, allocation or coercion throw in reach. `Math.*`
// calls narrow to the whitelist in pureMathProperty (the leaf scan's
// any-member admission includes `Math.random`, whose thread-local RNG
// state in std/math makes it impure), and `parseTo` narrows to the
// identity conversions (number/f64 source into a number/f64/bool target);
// the checked narrowings reject on their operand/result types.
class AlwaysInlineLeafScan final : public StructuralWalk {
public:
    AlwaysInlineLeafScan(
        const FunctionDeclaration& decl, const SemaResult& sema,
        const std::unordered_map<std::uint32_t, double>& numericConsts,
        std::function<bool(const std::string&)> hasValueBinding,
        std::function<bool(const std::string&)> unshadowedName,
        bool pureMode = false)
        : sema_(sema),
          numericConsts_(numericConsts),
          hasValueBinding_(std::move(hasValueBinding)),
          unshadowedName_(std::move(unshadowedName)),
          pureMode_(pureMode) {
        if (decl.isAsync || decl.isExported || !decl.body ||
            !decl.typeParams.empty() ||
            (!pureMode && decl.params.size() > kAlwaysInlineMaxParams)) {
            reject = true;
            return;
        }
        for (const auto& param : decl.params) {
            if (!param || param->isRef || param->isRest ||
                param->defaultValue || !param->name ||
                param->name->kind != NodeKind::Identifier) {
                reject = true;
                return;
            }
            paramBindings_.insert(param->nodeId);
        }
    }

    bool reject = false;

    void run(const FunctionDeclaration& decl) {
        if (!reject && decl.body) walk(*decl.body);
    }

protected:
    bool onNode(const Node& node) override {
        if (reject) return true;
        if (!pureMode_ && ++nodes_ > kAlwaysInlineMaxNodes) {
            reject = true;
            return true;
        }
        switch (node.kind) {
            case NodeKind::expressionstatement:
            case NodeKind::BlockStatement:
            case NodeKind::EmptyStatement:
            case NodeKind::VariableDeclaration:
            case NodeKind::IfStatement:
            case NodeKind::WhileStatement:
            case NodeKind::DoWhileStatement:
            case NodeKind::ForStatement:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement:
            case NodeKind::SwitchStatement:
            case NodeKind::BreakStatement:
            case NodeKind::ContinueStatement:
            case NodeKind::ReturnStatement:
            case NodeKind::ThrowStatement:
            case NodeKind::TryStatement:
            case NodeKind::LabeledStatement:
                if (!pureMode_ && ++statements_ > kAlwaysInlineMaxStatements) {
                    reject = true;
                    return true;
                }
                break;
            default:
                break;
        }
        switch (node.kind) {
            case NodeKind::ArrowFunction:
            case NodeKind::FunctionDeclaration:
            case NodeKind::ClassDeclaration:
            case NodeKind::EnumDeclaration:
            case NodeKind::AwaitExpr:
            case NodeKind::NewExpr:
            case NodeKind::TemplateLiteral:
            case NodeKind::AsExpr:
            case NodeKind::NonNullExpr:
            case NodeKind::ArrayPattern:
            case NodeKind::ObjectPattern:
            case NodeKind::ThisExpr:
            case NodeKind::IndexExpr:
            case NodeKind::ThrowStatement:
            case NodeKind::TryStatement:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement:
            case NodeKind::SpreadElement:
            case NodeKind::WeakExpr:
                reject = true;
                return true;
            case NodeKind::StringLiteral:
            case NodeKind::NullLiteral:
            case NodeKind::UndefinedLiteral:
            case NodeKind::RegExpLiteral:
            case NodeKind::ArrayLiteral:
            case NodeKind::ObjectLiteral:
            case NodeKind::RangeExpr:
            case NodeKind::WhileStatement:
            case NodeKind::DoWhileStatement:
            case NodeKind::ForStatement:
                // Pure mode only: allocating/non-numeric literals and loops
                // (termination unproved - see the class comment). The
                // always-inline verdict keeps admitting them.
                if (pureMode_) {
                    reject = true;
                    return true;
                }
                break;
            case NodeKind::UnaryExpr: {
                const auto& unary = static_cast<const UnaryExpr&>(node);
                if (unary.op == UnaryOp::Delete) {
                    reject = true;
                    return true;
                }
                if (pureMode_ &&
                    ((unary.op != UnaryOp::Negate && unary.op != UnaryOp::Plus &&
                      unary.op != UnaryOp::Not && unary.op != UnaryOp::BitNot) ||
                     !pureNodeOk(node) || !pureOperandOk(unary.operand.get()))) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::MemberExpr: {
                const auto& member = static_cast<const MemberExpr&>(node);
                if (member.optional || !isMathRoot(member.object.get())) {
                    reject = true;
                    return true;
                }
                if (pureMode_ && (!pureMathProperty(member.property) ||
                                  !pureNodeOk(node))) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::CallExpr: {
                const auto& call = static_cast<const CallExpr&>(node);
                const bool mathCall = mathCallAllowed(call);
                if (!mathCall && !parseToAllowed(call)) {
                    reject = true;
                    return true;
                }
                if (pureMode_ && !pureCallOk(call, mathCall)) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::BinaryExpr: {
                const auto& binary = static_cast<const BinaryExpr&>(node);
                if (pureMode_ &&
                    (binary.op == BinaryOp::In ||
                     binary.op == BinaryOp::Instanceof || !pureNodeOk(node) ||
                     !pureOperandOk(binary.left.get()) ||
                     !pureOperandOk(binary.right.get()))) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::LogicalExpr: {
                const auto& logical = static_cast<const LogicalExpr&>(node);
                if (pureMode_ &&
                    (logical.op == LogicalOp::Nullish || !pureNodeOk(node) ||
                     !pureOperandOk(logical.left.get()) ||
                     !pureOperandOk(logical.right.get()))) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::ConditionalExpr: {
                const auto& conditional =
                    static_cast<const ConditionalExpr&>(node);
                if (pureMode_ &&
                    (!pureNodeOk(node) ||
                     !pureOperandOk(conditional.condition.get()) ||
                     !pureOperandOk(conditional.whenTrue.get()) ||
                     !pureOperandOk(conditional.whenFalse.get()))) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::AssignmentExpr: {
                const auto& assignment =
                    static_cast<const AssignmentExpr&>(node);
                if (!assignment.target ||
                    assignment.target->kind != NodeKind::Identifier) {
                    reject = true;
                    return true;
                }
                // The target's own type is binding-checked in
                // writeIdentifier; the value must be numeric/bool here.
                if (pureMode_ && !pureOperandOk(assignment.value.get())) {
                    reject = true;
                    return true;
                }
                break;
            }
            case NodeKind::UpdateExpr: {
                const auto& update = static_cast<const UpdateExpr&>(node);
                if (!update.operand ||
                    update.operand->kind != NodeKind::Identifier) {
                    reject = true;
                    return true;
                }
                if (pureMode_ && !pureOperandOk(update.operand.get())) {
                    reject = true;
                    return true;
                }
                break;
            }
            default:
                break;
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        if (reject) return;
        const auto binding = alwaysInlineBindingOf(sema_, id.nodeId);
        if (!binding) {
            // Only the two admitted call roots read unbound: the `Math`
            // namespace and the `parseTo` builtin (admission itself is
            // decided at the CallExpr node).
            if ((id.name == "Math" && isMathRoot(&id)) ||
                (id.name == "parseTo" && unshadowedName_ &&
                 unshadowedName_("parseTo"))) {
                return;
            }
            reject = true;
            return;
        }
        if (paramBindings_.count(*binding) != 0 ||
            localBindings_.count(*binding) != 0 ||
            numericConsts_.count(*binding) != 0) {
            if (pureMode_ && !pureOperandOk(&id)) {
                reject = true;
            }
            return;
        }
        reject = true;
    }

    void writeIdentifier(const Identifier& id) override {
        if (reject) return;
        const auto binding = alwaysInlineBindingOf(sema_, id.nodeId);
        if (!binding || (paramBindings_.count(*binding) == 0 &&
                         localBindings_.count(*binding) == 0)) {
            reject = true;
            return;
        }
        if (pureMode_ && !pureOperandOk(&id)) {
            reject = true;
        }
    }

    void boundDeclarator(const VariableDeclarator& declaration) override {
        if (reject) return;
        if (!declaration.id ||
            declaration.id->kind != NodeKind::Identifier) {
            reject = true;
            return;
        }
        localBindings_.insert(declaration.nodeId);
        localNames_.insert(
            static_cast<const Identifier&>(*declaration.id).name);
    }

    void bindNames(const std::vector<std::string>& names, bool) override {
        // Declarator and for-header names arrive here after their
        // boundDeclarator recorded them; anything else (a catch binding)
        // is outside the admitted subset. Actual uses are binding-checked
        // in read/writeIdentifier either way.
        for (const std::string& name : names) {
            if (localNames_.count(name) == 0) reject = true;
        }
    }

    void enterFrame(const Node&, const ParamList*) override {
        reject = true;
    }
    void leaveFrame() override {}

private:
    bool isMathRoot(const Expr* e) const {
        if (!e || e->kind != NodeKind::Identifier) return false;
        const auto& id = static_cast<const Identifier&>(*e);
        return id.name == "Math" &&
               !alwaysInlineBindingOf(sema_, id.nodeId) &&
               (!hasValueBinding_ || !hasValueBinding_("Math"));
    }

    bool mathCallAllowed(const CallExpr& call) const {
        if (call.optional || !call.callee ||
            call.callee->kind != NodeKind::MemberExpr) {
            return false;
        }
        const auto& member = static_cast<const MemberExpr&>(*call.callee);
        return !member.optional && isMathRoot(member.object.get());
    }

    // The unshadowed `parseTo` builtin on one numeric argument: the
    // scalar-conversion call the spectral-norm kernel uses
    // (`1.0 / parseTo<f64>(den)`).
    bool parseToAllowed(const CallExpr& call) const {
        if (call.optional || !call.callee ||
            call.callee->kind != NodeKind::Identifier ||
            call.arguments.size() != 1 || !call.arguments.front() ||
            call.arguments.front()->kind == NodeKind::SpreadElement) {
            return false;
        }
        const auto& id = static_cast<const Identifier&>(*call.callee);
        if (id.name != "parseTo" ||
            alwaysInlineBindingOf(sema_, id.nodeId) ||
            (unshadowedName_ && !unshadowedName_("parseTo"))) {
            return false;
        }
        const Type* argType = sema_.typeOf(call.arguments.front()->nodeId);
        if (argType == nullptr) return false;
        Type base = *argType;
        if (base.isLiteral()) base = base.literalBaseType();
        return base.kind == TypeKind::Number ||
               base.kind == TypeKind::Native;
    }

    // Pure-mode type gate: `number`/`boolean`/`f64` only - the spellings
    // whose every operator lowering in this body is a direct double/bool
    // operation (or a verified-pure helper, see pureCallOk), never a
    // checked-integer helper, an allocation, or a coercion that can throw.
    bool pureTypeOk(const Type& t) const {
        const Type base = t.isLiteral() ? t.literalBaseType() : t;
        return base.kind == TypeKind::Number ||
               base.kind == TypeKind::Boolean ||
               (base.kind == TypeKind::Native && base.name == "f64");
    }

    bool pureNodeOk(const Node& node) const {
        const Type* t = sema_.typeOf(node.nodeId);
        return t != nullptr && pureTypeOk(*t);
    }

    // The binding's declared type (sema's symbol table, keyed by the same
    // declNodeId scheme as resolvedBindings): the fallback proof for a use
    // node sema did not type (a write target, say).
    bool pureBindingOk(std::uint32_t binding) const {
        const auto it = sema_.symbols.find(binding);
        return it != sema_.symbols.end() && pureTypeOk(it->second.type);
    }

    bool pureOperandOk(const Expr* e) const {
        if (!e) return false;
        if (pureNodeOk(*e)) return true;
        if (e->kind == NodeKind::Identifier) {
            const auto binding = alwaysInlineBindingOf(sema_, e->nodeId);
            return binding && pureBindingOk(*binding);
        }
        return false;
    }

    // The Math surface with a pure runtime backing (std/math): every
    // `Math.<fn>` lowering in src/std/math/codegen.cpp except `random`,
    // whose thread-local xoshiro state (cp3/std/math.hpp) reads and writes
    // memory across calls. The constants are `inline constexpr` reads.
    bool pureMathProperty(const std::string& property) const {
        static const char* const kPureMath[] = {
            "sqrt", "abs", "floor", "ceil", "round", "trunc", "cbrt",
            "log", "log2", "log10", "sin", "cos", "tan", "asin", "acos",
            "atan", "sinh", "cosh", "tanh", "asinh", "acosh", "atanh",
            "exp", "log1p", "sign", "pow", "min", "max", "gcd", "lcm",
            "clamp", "lerp", "atan2", "hypot", "PI", "E", "LN2", "LN10",
            "LOG2E", "LOG10E", "SQRT1_2", "SQRT2"};
        for (const char* name : kPureMath) {
            if (property == name) return true;
        }
        return false;
    }

    // Pure-mode call admission: a whitelisted Math call on numeric/bool
    // arguments with a numeric/bool result, or the identity `parseTo`
    // conversions only - a `number`/`f64` source into a
    // number/`boolean`/`f64` result, whose lowering is `toNumber` on a
    // double plus a cast (emit/call/call.cpp, `toNumber(double)` is the
    // identity). Every checked narrowing (native-integer source or
    // target) can throw and rejects on its operand/result types.
    bool pureCallOk(const CallExpr& call, bool mathCall) const {
        if (!pureNodeOk(call)) return false;
        if (mathCall) {
            const auto& member = static_cast<const MemberExpr&>(*call.callee);
            if (!pureMathProperty(member.property)) return false;
            for (const auto& arg : call.arguments) {
                if (!arg || !pureOperandOk(arg.get())) return false;
            }
            return true;
        }
        const Type* argType =
            sema_.typeOf(call.arguments.front()->nodeId);
        if (argType == nullptr) return false;
        const Type base =
            argType->isLiteral() ? argType->literalBaseType() : *argType;
        return base.kind == TypeKind::Number ||
               (base.kind == TypeKind::Native && base.name == "f64");
    }

    const SemaResult& sema_;
    const std::unordered_map<std::uint32_t, double>& numericConsts_;
    std::function<bool(const std::string&)> hasValueBinding_;
    std::function<bool(const std::string&)> unshadowedName_;
    bool pureMode_ = false;
    std::unordered_set<std::uint32_t> paramBindings_;
    std::unordered_set<std::uint32_t> localBindings_;
    std::unordered_set<std::string> localNames_;
    std::size_t nodes_ = 0;
    std::size_t statements_ = 0;
};

}  // namespace

// Records every function declared in this unit (including `export function`)
// and every local binding introduced by an import, so a builtin call/await
// rewrite can be checked against the names the unit actually declares.
void Generator::collectDeclaredNames(const Stmt& s) {
    if (s.kind == NodeKind::FunctionDeclaration) {
        const auto& fd = static_cast<const FunctionDeclaration&>(s);
        functions_.insert(fd.name);
        functionDecls_[fd.name] = &fd;
        if (fd.isAsync) {
            asyncFunctions_.insert(fd.name);
        }
    } else if (s.kind == NodeKind::ImportDeclaration) {
        const auto& imp = static_cast<const ImportDeclaration&>(s);
        auto note = [this](const std::string& name) {
            if (!name.empty()) importBindings_.insert(name);
        };
        note(imp.defaultBinding);
        note(imp.namespaceBinding);
        note(imp.alias);
        for (const auto& specifier : imp.specifiers) {
            if (!specifier) continue;
            note(specifier->local.empty() ? specifier->imported : specifier->local);
        }
    } else if (s.kind == NodeKind::ExportDeclaration) {
        const auto& ed = static_cast<const ExportDeclaration&>(s);
        if (ed.declaration) collectDeclaredNames(*ed.declaration);
    }
}

// The const-reference spelling for a proven array-read binding. The proof
// (support/array_refs.cpp) is per declarator, so only this spelling changes;
// the binding type the emitter records stays the element type.
//
// The emitted text must match the ordinary `arrayAt` spelling exactly, except
// that the element is bound by reference: the same bounds check and panic, the
// same index operand text (an enum index keeps its `static_cast<double>`),
// and the same element type. Every check here is a guard that fails closed to
// the copying spelling.
std::string Generator::arrayRefDeclText(const VariableDeclarator& d,
                                        const std::string& name) {
    if (arrayRefDecls_.count(d.nodeId) == 0) return std::string();
    if (!d.init || d.init->kind != NodeKind::IndexExpr) return std::string();
    const auto& ix = static_cast<const IndexExpr&>(*d.init);
    if (!ix.object || !ix.index) return std::string();
    // A narrowed-to-u8 receiver stores Array<std::uint8_t>; the element
    // reference would spell the cp3 element type (double/i64) against
    // arrayAtRef<E> over uint8 storage - a template mismatch. The narrow
    // arms in the index emitters already widen reads; keep the copying
    // spelling here (fail closed).
    if (ix.object->kind == NodeKind::Identifier) {
        const auto& recvId = static_cast<const Identifier&>(*ix.object);
        const auto binding = sema_.resolvedBindings.find(recvId.nodeId);
        if (binding != sema_.resolvedBindings.end() &&
            narrowU8ArrayDecls_.count(binding->second) != 0) {
            return std::string();
        }
    }
    const Type arr = effectiveType(*ix.object);
    CppInfo ec;
    if (arr.kind != TypeKind::Array ||
        !arrayElementInfo(arrayElemOf(arr), ec) || !ec.representable) {
        return std::string();
    }
    if (!admissibleArrayRefElement(ec)) {
        return std::string();
    }
    // A declared type is admitted only when it is exactly the element type
    // (sema type equality): an exact annotation spells identically to the
    // inferred binding, so the reference spelling matches the copying one
    // and no declared-type error report is bypassed (the element already
    // has the representable spelling checked above). A wider annotation
    // (`string | undefined`) is a different type -- and spells differently
    // in C++, which the `bindingCpp` check below also rejects.
    if (d.type) {
        std::optional<Type> announced = typeOfNode(*d.type);
        if (!announced) announced = resolvedBindingType(d);
        if (!announced || announced->isUnknown() || announced->isError() ||
            *announced != arrayElemOf(arr)) {
            return std::string();
        }
    }
    // The binding's own type must be the element type: a binding the
    // ordinary lowering spells differently (an optional, a cell) keeps the
    // copying form.
    const CppInfo ci = bindingCpp(d);
    if (!ci.representable || ci.cpp != ec.cpp || ci.shape != ec.shape) {
        return std::string();
    }
    // A shared cell is read through `get()` and written through `set()`; a
    // reference binding is neither.
    if (isCell(name)) return std::string();
    needsTypedArray_ = true;
    return "const " + ec.cpp + "& " + name +
           " = ::cp3::runtime::arrayAtRef<" + ec.cpp + ">(" +
           expr(*ix.object) + ", " + indexOperandText(*ix.index) + ")";
}

// The borrowed-view spelling for a proven slice/substring binding
// (support/core/string_refs.cpp). The proof is per declarator: the owner
// string cannot be mutated, ref-aliased, captured or exported anywhere in
// the unit, and every read of this binding sits in a consumer shape a
// `std::string_view` value satisfies; the binding type the emitter records
// stays cp3 `string`, so consumer classification is unchanged.
//
// The initializer text is exactly the borrowed-range spelling the inline
// slice forms already emit (`emitBorrowedStringRange` ->
// `strings::sliceView`/`substringView` over the owner identifier), which
// keeps the runtime normalization (negative indices, clamping, argument
// order) identical to the owning `slice`/`substring` result. Every check
// here is a guard that fails closed to the owning spelling: a receiver
// that is not a plain identifier, a cell spelling on either binding, or
// a declared type other than exactly `string`. A chained slice over
// another borrowed binding forms its view directly over that
// view-typed binding (`sliceViewFromView`), inheriting the root-owner
// proof transitively.
std::string Generator::stringRefDeclText(const VariableDeclarator& d,
                                         const std::string& name) {
    if (stringRefDecls_.count(d.nodeId) == 0) return std::string();
    if (!d.init || d.init->kind != NodeKind::CallExpr) return std::string();
    const auto& call = static_cast<const CallExpr&>(*d.init);
    if (call.optional || !call.callee ||
        call.callee->kind != NodeKind::MemberExpr) {
        return std::string();
    }
    const auto& method = static_cast<const MemberExpr&>(*call.callee);
    if (method.optional || !method.object ||
        method.object->kind != NodeKind::Identifier ||
        (method.property != "slice" && method.property != "substring")) {
        return std::string();
    }
    // A slice over another borrowed binding is admitted: the receiver
    // binding is view-typed and the borrowed-range emission spells the
    // `*FromView` helpers over it directly (no converting temporary).
    const auto& recvId = static_cast<const Identifier&>(*method.object);
    const auto ownerBinding = sema_.resolvedBindings.find(recvId.nodeId);
    if (ownerBinding == sema_.resolvedBindings.end()) {
        return std::string();
    }
    // A declared type is admitted only when it is exactly `string` (the
    // array-ref rule): only then does the annotation spell identically to
    // the inferred binding, so the view spelling matches the owning one.
    if (d.type) {
        std::optional<Type> announced = typeOfNode(*d.type);
        if (!announced) announced = resolvedBindingType(d);
        if (!announced || announced->kind != TypeKind::String ||
            announced->isLiteral() || !announced->name.empty()) {
            return std::string();
        }
    }
    // The binding's own type must be plain `string`: a binding the
    // ordinary lowering spells differently (an optional, a cell) keeps
    // the owning form.
    const CppInfo ci = bindingCpp(d);
    if (!ci.representable || ci.shape != Shape::String ||
        ci.cpp != "std::string") {
        return std::string();
    }
    // A shared cell is read through `get()`; a view binding is neither a
    // cell nor a view into a cell's possibly-reseated storage.
    if (isCell(name)) return std::string();
    if (const auto owner = lookup(recvId.name);
        owner && owner->cell) {
        return std::string();
    }
    const std::string range = emitBorrowedStringRange(*d.init);
    if (range.empty()) return std::string();
    return "const std::string_view " + name + " = " + range;
}

void Generator::emitTopLevel(const Stmt& s, std::string& decls, std::string& defs,
                             std::string& mainBody) {
    switch (s.kind) {
        case NodeKind::ImportDeclaration:
            return;
        case NodeKind::FunctionDeclaration:
            addFunction(static_cast<const FunctionDeclaration&>(s), decls, defs);
            return;
        case NodeKind::VariableDeclaration:
            // Module-scope bindings are namespace-scope globals: functions
            // declared around them must be able to read them (S1).
            emitModuleVar(static_cast<const VariableDeclaration&>(s), decls,
                          mainBody);
            return;
        case NodeKind::ExportDeclaration:
            emitExport(static_cast<const ExportDeclaration&>(s), decls, defs, mainBody);
            return;
        case NodeKind::ClassDeclaration:
            // A class declaration (spec 15) is registered up front and emits
            // its struct in `emitAllClasses` (after the walk).
            emitTopLevelClass(static_cast<const ClassDeclaration&>(s));
            return;
        case NodeKind::TypeAliasDeclaration:
            // A type alias is a compile-time name for a type: it emits no C++
            // of its own. Every use site carries the resolved type (sema
            // publishes it in the node-type table), so the alias itself is
            // erased - like an interface declaration.
            return;
        case NodeKind::EnumDeclaration:
            // Resolved and emitted as a whole by collectEnums before the emit
            // walk (src/emit/enum.cpp); the statement itself emits nothing.
            return;
        case NodeKind::InterfaceDeclaration:
            // An interface is a structure-only record shape: registered and
            // reified only for `JSON.parse<T>` uses (src/std/json/codegen.cpp);
            // otherwise it stays erased.
            emitJsonInterface(static_cast<const InterfaceDeclaration&>(s));
            return;
        default:
            stmt(s, mainBody, 1);
            return;
    }
}

// A function-local enum (spec 04): the C++ `enum class` cannot live inside a
// function, so the declaration is namespace scoped - the same shape as a
// top-level enum, whose text `collectEnums` (emit/enum.cpp) emits. The
// statement itself emits nothing. A name that is already taken cannot have a
// second namespace-scoped declaration: that is a duplicate.
void Generator::emitLocalEnum(const Stmt& s) {
    if (intMode_) {
        // The int64 fast-path attempt emits the body twice (the fast one and
        // the ordinary fallback): fail the attempt and let the ordinary pass
        // declare the enum once.
        intFail();
        return;
    }
    const auto& e = static_cast<const EnumDeclaration&>(s);
    if (!e.name.empty() && enums_.count(e.name) != 0) {
        reportCodegenError(s, diagcode::kDuplicateDeclaration,
                           "duplicate enum name '" + e.name +
                               "' (the enum declarations of a unit share one "
                               "namespace scope)");
        return;
    }
    collectEnum(&e);
}

void Generator::emitExport(const ExportDeclaration& ed, std::string& decls,
                           std::string& defs, std::string& mainBody) {
    if (ed.declaration) {
        emitTopLevel(*ed.declaration, decls, defs, mainBody);
        return;
    }
    if (ed.defaultExpr) {
        // A whole-program build: an identifier default export is exactly the
        // named binding the link table already exposes under its qualified
        // C++ name. An object literal default export is lowered here to a
        // stable module-scope binding so importers can reach it through the
        // link table (detail/program_link.cpp `__cp3_default_export`); the
        // shape struct is spellable in every TU that uses it, so the
        // importer can call its function members the same way. An arrow
        // literal default has no stable storage to bind; a use reports the
        // link miss, so the declaration itself stays quiet.
        if (programMode_) {
            const NodeKind kind = ed.defaultExpr->kind;
            if (kind == NodeKind::Identifier || kind == NodeKind::ArrowFunction) {
                return;
            }
            if (kind == NodeKind::ObjectLiteral) {
                const std::string rawName = "__cp3_default_export";
                const std::string name = mapIdent(rawName);
                const Type initType = effectiveType(*ed.defaultExpr);
                const CppInfo ci = classify(initType);
                if (ci.shape == Shape::Object) {
                    const std::optional<Type> savedExpected = expected_;
                    expected_ = ci.type;
                    const std::string initText = expr(*ed.defaultExpr);
                    expected_ = savedExpected;
                    if (scaleMode_) {
                        line(decls, 1, "inline thread_local " + ci.cpp + " " +
                                           name + "{};");
                    } else {
                        line(decls, 1, "inline " + ci.cpp + " " + name + "{};");
                    }
                    line(mainBody, 1, moduleRef(rawName) + " = " + initText + ";");
                    declare(rawName, std::optional<Type>(initType),
                            /*cell=*/false, /*global=*/true);
                }
                return;
            }
        }
        emitLineDirective(ed, mainBody);
        line(mainBody, 1, expr(*ed.defaultExpr) + ";");
        return;
    }
    // A module-link export (`export { a }`, `export { a } from "m"`,
    // `export * from "m"`): the export surface belongs to the module loader
    // (src/modules) and, in a whole-program build, to the link table
    // (detail/program_link.h), which resolves every exported name to the
    // qualified C++ name of the unit that owns it. The C++ side has nothing
    // to add: the names a list exports are already declared in this unit's
    // namespace, and a re-exported name is reached through the link table.
    return;
}


void Generator::addFunction(const FunctionDeclaration& fd, std::string& decls,
                            std::string& defs) {
    if (fd.isAsync) {
        // spec §14: `async function f(): T` is a coroutine returning
        // `Promise<T>`; the loop must be driven before the process exits so its
        // continuations (and any rejection report) run.
        needsEventLoop_ = true;
    }
    // Real C++ function templates (spec §16): every signature line carries the
    // `template <typename T, ...>` prefix (support/generic.cpp).
    const std::string prefix = templatePrefix(fd);
    const std::string ret = functionReturnType(fd);
    std::vector<std::string> paramsDecl;
    std::vector<std::string> paramsDef;
    paramsDecl.reserve(fd.params.size());
    paramsDef.reserve(fd.params.size());
    for (std::size_t i = 0; i < fd.params.size(); ++i) {
        if (!fd.params[i]) continue;
        paramsDecl.push_back(parameterText(*fd.params[i], fd, i, true));
        paramsDef.push_back(parameterText(*fd.params[i], fd, i, false));
    }
    const std::string head = ret + " " + mapIdent(fd.name) + "(";
    // Default arguments belong on the forward declaration only; repeating
    // them on the definition is a C++ error.
    std::string signatureDecl = prefix + head + joinStrings(paramsDecl, ", ") + ")";
    std::string signatureDef = prefix + head + joinStrings(paramsDef, ", ") + ")";
    // Proved `noexcept` (ROADMAP: emit proved __restrict/const/noexcept):
    // only a single-unit, non-generic, non-async function returning
    // `double`/`bool` whose body is straight-line numeric/boolean code over
    // its own parameters and locals. The walk admits no calls, allocations,
    // index/member reads, loops or `throw`, and every name read must be a
    // parameter or a local declared earlier in the body -- so no global,
    // cell or foreign call can enter the proof, and every admitted
    // expression lowers to a direct C++ arithmetic/comparison operator on
    // `double`/`bool` values (no runtime helper, no allocation).
    const bool noThrowProved = [&]() -> bool {
        if (programMode_ || fd.isAsync || fd.body == nullptr ||
            !fd.typeParams.empty() || (ret != "double" && ret != "bool")) {
            return false;
        }
        std::function<bool(const Expr&, const std::unordered_set<std::string>&)>
            exprOk;
        std::function<bool(const Stmt&, std::unordered_set<std::string>&)>
            stmtOk;
        exprOk = [&](const Expr& e,
                     const std::unordered_set<std::string>& locals) -> bool {
            const Shape shape = classify(effectiveType(e)).shape;
            if (shape != Shape::Number && shape != Shape::Bool) return false;
            switch (e.kind) {
                case NodeKind::NumberLiteral:
                case NodeKind::BoolLiteral:
                    return true;
                case NodeKind::Identifier: {
                    const auto& id = static_cast<const Identifier&>(e);
                    return locals.count(id.name) != 0;
                }
                case NodeKind::BinaryExpr: {
                    const auto& b = static_cast<const BinaryExpr&>(e);
                    switch (b.op) {
                        case BinaryOp::Add:
                        case BinaryOp::Subtract:
                        case BinaryOp::Multiply:
                        case BinaryOp::Divide:
                        case BinaryOp::LessThan:
                        case BinaryOp::GreaterThan:
                        case BinaryOp::LessThanEqual:
                        case BinaryOp::GreaterThanEqual:
                        case BinaryOp::Equal:
                        case BinaryOp::NotEqual:
                        case BinaryOp::StrictEqual:
                        case BinaryOp::StrictNotEqual:
                            break;
                        default:
                            return false;
                    }
                    return b.left && b.right && exprOk(*b.left, locals) &&
                           exprOk(*b.right, locals);
                }
                case NodeKind::LogicalExpr: {
                    const auto& l = static_cast<const LogicalExpr&>(e);
                    if (l.op == LogicalOp::Nullish || !l.left || !l.right) {
                        return false;
                    }
                    // Mixed `double`/`bool` operands take the mixed-value
                    // lowering in emitLogical; only a same-shape pair lowers
                    // to the direct truthiness test over plain values.
                    if (classify(effectiveType(*l.left)).shape !=
                        classify(effectiveType(*l.right)).shape) {
                        return false;
                    }
                    return exprOk(*l.left, locals) && exprOk(*l.right, locals);
                }
                case NodeKind::UnaryExpr: {
                    const auto& u = static_cast<const UnaryExpr&>(e);
                    return (u.op == UnaryOp::Negate || u.op == UnaryOp::Plus ||
                            u.op == UnaryOp::Not) &&
                           u.operand && exprOk(*u.operand, locals);
                }
                case NodeKind::ConditionalExpr: {
                    const auto& c = static_cast<const ConditionalExpr&>(e);
                    return c.condition && c.whenTrue && c.whenFalse &&
                           exprOk(*c.condition, locals) &&
                           exprOk(*c.whenTrue, locals) &&
                           exprOk(*c.whenFalse, locals);
                }
                case NodeKind::UpdateExpr: {
                    const auto& u = static_cast<const UpdateExpr&>(e);
                    return u.operand &&
                           u.operand->kind == NodeKind::Identifier &&
                           locals.count(static_cast<const Identifier&>(
                                            *u.operand)
                                            .name) != 0;
                }
                case NodeKind::AssignmentExpr: {
                    const auto& a = static_cast<const AssignmentExpr&>(e);
                    if (!a.target ||
                        a.target->kind != NodeKind::Identifier || !a.value ||
                        locals.count(static_cast<const Identifier&>(*a.target)
                                         .name) == 0) {
                        return false;
                    }
                    switch (a.op) {
                        case AssignOp::Assign:
                        case AssignOp::Add:
                        case AssignOp::Subtract:
                        case AssignOp::Multiply:
                        case AssignOp::Divide:
                            break;
                        default:
                            return false;
                    }
                    return exprOk(*a.value, locals);
                }
                default:
                    return false;
            }
        };
        stmtOk = [&](const Stmt& s,
                     std::unordered_set<std::string>& locals) -> bool {
            switch (s.kind) {
                case NodeKind::BlockStatement: {
                    const std::unordered_set<std::string> saved = locals;
                    const auto& block = static_cast<const BlockStatement&>(s);
                    for (const auto& inner : block.body) {
                        if (!inner || !stmtOk(*inner, locals)) {
                            locals = saved;
                            return false;
                        }
                    }
                    locals = saved;
                    return true;
                }
                case NodeKind::EmptyStatement:
                    return true;
                case NodeKind::VariableDeclaration: {
                    const auto& vd =
                        static_cast<const VariableDeclaration&>(s);
                    for (const auto& item : vd.declarations) {
                        if (!item || !item->id ||
                            item->id->kind != NodeKind::Identifier) {
                            return false;
                        }
                        if (item->init) {
                            if (!exprOk(*item->init, locals)) return false;
                        } else if (const auto bt = bindingType(*item)) {
                            const Shape shape = classify(*bt).shape;
                            if (shape != Shape::Number &&
                                shape != Shape::Bool) {
                                return false;
                            }
                        } else {
                            return false;
                        }
                        locals.insert(
                            static_cast<const Identifier&>(*item->id).name);
                    }
                    return true;
                }
                case NodeKind::expressionstatement: {
                    const auto& es =
                        static_cast<const expressionstatement&>(s);
                    return es.expression && exprOk(*es.expression, locals);
                }
                case NodeKind::ReturnStatement: {
                    const auto& r = static_cast<const ReturnStatement&>(s);
                    return r.argument && exprOk(*r.argument, locals);
                }
                case NodeKind::IfStatement: {
                    const auto& branch = static_cast<const IfStatement&>(s);
                    if (!branch.condition ||
                        !exprOk(*branch.condition, locals) ||
                        !branch.thenBranch) {
                        return false;
                    }
                    const std::unordered_set<std::string> saved = locals;
                    if (!stmtOk(*branch.thenBranch, locals)) return false;
                    locals = saved;
                    return !branch.elseBranch ||
                           stmtOk(*branch.elseBranch, locals);
                }
                default:
                    return false;
            }
        };
        std::unordered_set<std::string> locals;
        for (const auto& p : fd.params) {
            if (!p) return false;
            const Identifier* id = parameterIdentifier(*p);
            if (!id) return false;
            locals.insert(id->name);
        }
        return stmtOk(*fd.body, locals);
    }();

    // Proved always-inline: AlwaysInlineLeafScan (the anonymous namespace
    // above) mirrors PureLeafFunctionScan's leaf-purity rules and adds the
    // size caps, so a qualifying body is small and calls at most the pure
    // `Math.*` / `parseTo` leaves - big, recursive-by-call, async, generic
    // and impure (global-writing) bodies keep the ordinary spelling. The
    // hint rides on the definition only: the forward declaration is shared
    // with the generated header, and marking it `inline` there would change
    // the function's linkage in every TU that merely declares it (an
    // ill-formed-no-diagnostic-required shape when the body is not visible
    // there), while the body is visible exactly where the definition lands.
    // Computed here, once per emission of this declaration; `functions_` /
    // `importBindings_` / `numericConstBindings_` are settled before the
    // emit walk, so the verdict cannot drift between the two spellings.
    const bool alwaysInlineProved = [&]() -> bool {
        AlwaysInlineLeafScan scan(fd, sema_, numericConstBindings_,
                                  [this](const std::string& name) {
                                      return hasValueBinding(name);
                                  },
                                  [this](const std::string& name) {
                                      return functions_.count(name) == 0 &&
                                             importBindings_.count(name) == 0 &&
                                             !hasValueBinding(name);
                                  });
        if (scan.reject) return false;
        scan.run(fd);
        return !scan.reject;
    }();

    // int64 fast path (D64, int_mode.cpp): attempt the body once with every
    // `number` lowered to a guarded std::int64_t. A discarded attempt leaves
    // the ordinary double body below as the only lowering; a kept one is
    // emitted next to it, and the wrapper guards the arguments once and calls
    // it, falling through to the ordinary body when a guard bails.
    const bool tryFast = fd.typeParams.empty() && fd.body && intEligible(fd, ret);
    std::string fastBody;
    bool fastKept = false;
    if (tryFast) fastBody = intBody(fd, fastKept);

    // Proved pure: AlwaysInlineLeafScan in pure mode (the class comment
    // above) - the leaf rules with the size caps lifted, no loops, and
    // every operand/result typed number/boolean/f64, so the body can
    // neither write outside its own frame, allocate, nor throw: the only
    // calls are whitelisted Math leaves and identity parseTo conversions.
    // Numeric module consts may be read (they are immutable at the cp3
    // level, and pure - unlike const - permits reading globals), which is
    // also why no `const` hint is emitted anywhere: it would additionally
    // promise zero memory reads (Math constants, initializer-list
    // arguments and libm errno make that proof strictly harder) for a
    // marginal CSE gain over pure. Two further gates fail closed: the
    // return spelling must be double/bool (a pure signature over a
    // string/handle return would drag allocation/refcount copies into the
    // promise), and a kept int64 fast path excludes the hint (the ordinary
    // definition then dispatches into the checked fast body, whose effects
    // are not this scan's). The hint rides on the definition only, like
    // always-inline: `pure` reads no ABI, so the header declaration every
    // TU shares needs no matching spelling. Sema's FunctionEffects summary
    // is deliberately not consulted: its builtin whitelist omits parseTo
    // and it marks every Math call mayTrap (the same documented reason
    // PureLeafFunctionScan re-derives purity instead).
    const bool pureProved = [&]() -> bool {
        if (fastKept || (ret != "double" && ret != "bool")) return false;
        AlwaysInlineLeafScan scan(fd, sema_, numericConstBindings_,
                                  [this](const std::string& name) {
                                      return hasValueBinding(name);
                                  },
                                  [this](const std::string& name) {
                                      return functions_.count(name) == 0 &&
                                             importBindings_.count(name) == 0 &&
                                             !hasValueBinding(name);
                                  },
                                  /*pureMode=*/true);
        if (scan.reject) return false;
        scan.run(fd);
        return !scan.reject;
    }();

    // The proved spec rides on both ordinary spellings (the forward
    // declaration and the definition are emitted from here, so they agree);
    // a kept int64 fast body has its own signature and stays unspecified.
    if (!fastKept && noThrowProved) {
        signatureDecl += " noexcept";
        signatureDef += " noexcept";
    }
    line(decls, 1, signatureDecl + ";");

    const std::string body = plainBody(fd, ret);
    if (fastKept) {
        line(decls, 1, intSignature(fd) + ";");
        emitLineDirective(fd, defs);
        defs += intSignature(fd) + " {\n" + fastBody + "}\n\n";
    }
    const std::string prologue = fastKept ? intWrapperPrologue(fd) : std::string();
    // A function template: the definition must be visible in every TU that
    // instantiates it. Emit its body in the shared header instead of this
    // unit's TU; the unit TU emits no matching definition (the header's copy
    // is identical). Non-generic functions keep the unit-TU definition.
    std::string& bodyDecls = fd.typeParams.empty() ? defs : decls;
    // A qualifying function is never generic, so bodyDecls is defs here and
    // the macro block lands once per TU (searched for, not assumed absent:
    // defs is the accumulated definition stream of this unit). The block
    // precedes the line directive so `#line` still pins the signature - and
    // the body after it - to the function line.
    if (alwaysInlineProved &&
        bodyDecls.find(kAlwaysInlineMacroLine) == std::string::npos) {
        bodyDecls += kAlwaysInlineMacroBlock;
    }
    if (pureProved && bodyDecls.find(kPureMacroLine) == std::string::npos) {
        bodyDecls += kPureMacroBlock;
    }
    emitLineDirective(fd, bodyDecls);
    // Attributes ride after the template prefix: an unannotated
    // parameter makes the emitter spell a template (cp3_T0) even though
    // fd.typeParams is empty, and `CP3_ALWAYS_INLINE template <...>` is
    // ill-formed (overload-return-1 regression).
    bodyDecls += prefix +
                 std::string(alwaysInlineProved ? "CP3_ALWAYS_INLINE " : "") +
                 (pureProved ? "CP3_PURE " : "") +
                 signatureDef.substr(prefix.size()) + " {\n";
    // The prologue is structural: pin its lines to the function line so the
    // wrapper's argument stores cannot pose as statements of their own (the
    // source line counter would otherwise drift one line per statement).
    emitMappedRaw(fd, prologue, bodyDecls);
    bodyDecls += body + "}\n\n";
}

// The ordinary lowering of a function body: cp3 `number` stays a double. This
// is the definition of record (the signature/type reports happen here, once,
// whether or not an int64 fast path was kept) and the fallback the wrapper
// re-runs.
std::string Generator::plainBody(const FunctionDeclaration& fd, const std::string& ret) {
    const std::string savedReturn = currentReturn_;
    const std::optional<Type> savedReturnType = currentReturnType_;
    if (fd.isAsync) {
        // Inside the coroutine `return expr` yields the promise's VALUE type
        // (`co_return expr`), not the C++ signature's `Promise<T>` spelling.
        const Type value = asyncValueType(fd);
        const CppInfo ci = classify(value);
        if (const auto tuple = tupleSpelling(value)) {
            currentReturn_ = *tuple;
        } else {
            currentReturn_ = (ci.representable && ci.shape != Shape::Void)
                                 ? ci.cpp
                                 : "void";
        }
        currentReturnType_ = value;
    } else {
        currentReturn_ = ret;
        currentReturnType_ = returnValueType(fd);
    }

    const std::optional<Type> savedExpected = expected_;
    expected_ = currentReturnType_;
    const bool savedInAsync = inAsyncBody_;
    inAsyncBody_ = fd.isAsync;
    const std::uint32_t savedFrame = currentFrameId_;
    currentFrameId_ = fd.nodeId;
    const bool savedTuple = currentReturnTuple_;
    // A tuple-returning body lowers `return [a, b]` to `std::make_tuple`
    // (support/generic.cpp).
    currentReturnTuple_ = currentReturn_.rfind("std::tuple<", 0) == 0;
    ++nestingDepth_;

    std::string body;
    pushScope();
    // A generic function's type parameters are names in its body scope; the
    // parameter/return spellings resolved above already use them (spec §16).
    for (const auto& tp : fd.typeParams) {
        if (!tp) continue;
        declare(mapIdent(tp->name),
                Type::named(TypeKind::TypeParam, tp->name));
    }
    for (std::size_t i = 0; i < fd.params.size(); ++i) {
        const Parameter& p = *fd.params[i];
        if (const Identifier* id = parameterIdentifier(p)) {
            declare(id->name, parameterType(p, fd, i));
        }
    }
    // A destructured parameter unpacks in the prologue; the C++ parameter is
    // the generated handle `parameterText` spelled (emit/patterns.cpp).
    emitPatternParams(fd, body, 1);
    if (fd.body) {
        stmt(*fd.body, body, 1);
        if (fd.isAsync) {
            // A coroutine must not fall off its end (sema already proved the
            // cp3 body returns on every path); this keeps the C++ valid for the
            // paths a `throw` guards, e.g. a body ending in `throw`.
            line(body, 1, currentReturn_ == "void" ? "co_return;" : "co_return {};");
        }
    } else {
        line(body, 1, "// declaration without a body");
    }
    if (fd.body && !fd.isAsync && ret != "void" && ret != "auto") {
        // The sync twin of the coroutine guard above: a body with a non-void
        // return type must not fall off its end (a function declared
        // `: undefined` with no `return` reaches the end). In C++ that is
        // undefined behavior, which clang at -O2 exploits (an inlined
        // callback's effects vanish; a stored callback traps with int3 on
        // invocation). `auto` is excluded: a deduced return cannot be
        // deduced from a braced list, and such a body (a `firstReturnedExpr`
        // exists) returns on every path.
        line(body, 1, "return {};");
    }
    popScope();

    --nestingDepth_;
    currentFrameId_ = savedFrame;
    inAsyncBody_ = savedInAsync;
    expected_ = savedExpected;
    currentReturnTuple_ = savedTuple;
    currentReturn_ = savedReturn;
    currentReturnType_ = savedReturnType;
    return body;
}

// The cp3 type of the value a function returns: the annotation first, then
// sema's resolved signature, then the first `return` in the body. The first
// candidate with a C++ spelling wins, so a nominal annotation sema resolved to
// a structural label still lowers by its shape; a function whose candidates
// are all unrepresentable keeps the first one (the caller reports it).
std::optional<Type> Generator::returnValueType(const FunctionDeclaration& fd) const {
    std::vector<Type> candidates;
    if (fd.returnType) {
        if (auto t = typeOfNode(*fd.returnType)) candidates.push_back(*t);
    }
    auto it = sema_.functions.find(fd.nodeId);
    if (it != sema_.functions.end()) {
        const Type& t = it->second.returnType;
        if (!t.isUnknown() && !t.isError()) candidates.push_back(t);
    }
    if (fd.body) {
        if (const Expr* returned = firstReturnedExpr(*fd.body)) {
            const Type t = effectiveType(*returned);
            if (!t.isUnknown() && !t.isError()) candidates.push_back(t);
        }
    }
    if (candidates.empty()) return std::nullopt;
    for (const Type& t : candidates) {
        if (classify(t).representable) return t;
    }
    return candidates.front();
}

std::string Generator::functionReturnType(const FunctionDeclaration& fd) {
    if (fd.isAsync) {
        // An `async function` never returns its annotated value type directly:
        // the C++ signature is the coroutine's promise type (spec §14). A tuple
        // value is spellable even when an element is a record or class handle.
        const Type value = asyncValueType(fd);
        if (const auto tuple = tupleSpelling(value)) {
            return "::cp3::runtime::Promise<" + *tuple + ">";
        }
        const CppInfo ci = classify(detail::promiseOf(value));
        if (ci.representable) return ci.cpp;
        reportUnsupported(fd, diagcode::kTypeMismatch,
                          "type mismatch: this async function's value type has "
                          "no C++ spelling");
        return "void";
    }
    // A tuple return type has a `std::tuple` spelling regardless of whether its
    // elements are primitive, so resolve it before the general value-type
    // fallback (which may otherwise pick a narrower returned expression type).
    if (fd.returnType) {
        if (auto t = typeOfNode(*fd.returnType)) {
            if (const auto tuple = tupleSpelling(*t)) return *tuple;
            if (isTupleType(*t)) {
                reportUnsupported(fd, diagcode::kTypeMismatch,
                                  "type mismatch: this return type has no C++ "
                                  "spelling");
                return "void";
            }
        }
    }
    auto signature = sema_.functions.find(fd.nodeId);
    if (signature != sema_.functions.end()) {
        if (const auto tuple = tupleSpelling(signature->second.returnType)) {
            return *tuple;
        }
    }
    // A generic function's annotation names its own type parameters (`T`, `T[]`,
    // `[A, B]`); the resolved signature is the only place those are known
    // (spec §16).
    if (!fd.typeParams.empty()) {
        if (signature != sema_.functions.end()) {
            const CppInfo ci = classify(signature->second.returnType);
            if (ci.representable) return ci.cpp;
        }
    }
    if (auto value = returnValueType(fd)) {
        const CppInfo ci = classify(*value);
        if (ci.representable) return ci.cpp;
        if (!value->isUnknown()) {
            reportUnsupported(fd, diagcode::kTypeMismatch,
                              "type mismatch: this return type has no C++ "
                              "spelling");
            return "void";
        }
    }
    // An unannotated function whose only return value has an unknown type
    // (`function f(x) { return x; }`, an untyped parameter) has no cp3 type to
    // spell, but C++ can deduce it. A function with no returned value stays
    // `void`.
    if (fd.body && firstReturnedExpr(*fd.body)) return "auto";
    return "void";
}

// The cp3 value type an `async function` yields (the `Promise<T>`'s `T`).
// An annotation wins (`Promise<T>` or the permissive plain `T`); otherwise the
// sema side table carries it: for an async function `FunctionInfo.returnType`
// is the `Promise<T>` the call yields, resolved after the body was checked.
Type Generator::asyncValueType(const FunctionDeclaration& fd) const {
    if (fd.returnType) {
        if (auto t = typeOfNode(*fd.returnType)) {
            const Type value = detail::isPromiseType(*t)
                                   ? detail::promiseValue(*t)
                                   : *t;
            if (!value.isUnknown() && !value.isError()) return value;
        }
    }
    auto it = sema_.functions.find(fd.nodeId);
    if (it != sema_.functions.end() && detail::isPromiseType(it->second.returnType)) {
        const Type value = detail::promiseValue(it->second.returnType);
        if (!value.isUnknown() && !value.isError()) return value;
    }
    // An `unknown` annotation has no C++ spelling, but the first returned
    // expression still fixes the promise's carried value (the same concrete
    // deduction an unannotated synchronous function gets).
    if (fd.body) {
        if (const Expr* returned = firstReturnedExpr(*fd.body)) {
            const Type t = effectiveType(*returned);
            if (!t.isUnknown() && !t.isError()) return t;
        }
    }
    return Type::unknown();
}

// The value type an `async method` yields (spec 14). The annotation may name
// `Promise<T>` (the promise is what the call yields) or a plain `T` (the
// permissive spelling); an unannotated method deduces from its first return.
Type Generator::asyncValueType(const MethodDeclaration& md) const {
    if (md.returnType) {
        if (auto t = typeOfNode(*md.returnType)) {
            if (detail::isPromiseType(*t)) {
                const Type v = detail::promiseValue(*t);
                if (!v.isUnknown() && !v.isError()) return v;
            } else if (!t->isUnknown() && !t->isError()) {
                return *t;
            }
        }
    }
    // An `unknown` annotation has no C++ spelling, but the first returned
    // expression still fixes the promise's carried value (the same concrete
    // deduction an unannotated synchronous method gets).
    if (md.body) {
        if (const Expr* returned = firstReturnedExpr(*md.body)) {
            const Type t = effectiveType(*returned);
            if (!t.isUnknown() && !t.isError()) return t;
        }
    }
    return Type::unknown();
}

const Expr* Generator::firstReturnedExpr(const Stmt& s) const {
    if (s.kind == NodeKind::ReturnStatement) {
        const auto& r = static_cast<const ReturnStatement&>(s);
        return r.argument.get();
    }
    if (s.kind == NodeKind::BlockStatement) {
        for (const auto& child : static_cast<const BlockStatement&>(s).body) {
            if (child) {
                if (const Expr* found = firstReturnedExpr(*child)) return found;
            }
        }
    }
    if (s.kind == NodeKind::IfStatement) {
        const auto& is = static_cast<const IfStatement&>(s);
        if (is.thenBranch) {
            if (const Expr* found = firstReturnedExpr(*is.thenBranch)) return found;
        }
        if (is.elseBranch) {
            if (const Expr* found = firstReturnedExpr(*is.elseBranch)) return found;
        }
    }
    return nullptr;
}

}  // namespace cp3
