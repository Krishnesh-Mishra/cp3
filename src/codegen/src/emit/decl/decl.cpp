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
#include "emit/class/auto_weak.h"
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

// The binding shapes `arrayRefDeclText` may bind by reference for a
// field-read or identifier-alias declarator: the counted handles and
// nested arrays above, bare or behind `OptionalHandle<H>` (the
// `Node | null` field/parameter shape). Mirrors the proof-side gate
// in support/core/array_refs.cpp (`fieldRefShapeOk`).
bool admissibleFieldRefElement(const CppInfo& ci) {
    if (!ci.representable) return false;
    // Bare shapes: a nested array or a counted class handle only —
    // scalars keep the whole-unit index admission and never borrow a
    // field slot here.
    if (ci.shape == Shape::Array) {
        return ci.cpp.rfind("::cp3::runtime::Array<", 0) == 0;
    }
    if (ci.shape == Shape::ClassRef) {
        return ci.cpp.rfind("::cp3::runtime::Ref<", 0) == 0 ||
               ci.cpp.rfind("::cp3::runtime::LocalRef<", 0) == 0 ||
               ci.cpp.rfind("::cp3::runtime::CycleRef<", 0) == 0;
    }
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
    "#define CP3_ALWAYS_INLINE __attribute__((always_inline))\n";
constexpr const char* kAlwaysInlineMacroBlock =
    "#ifndef CP3_ALWAYS_INLINE\n"
    "#if defined(_MSC_VER)\n"
    "#define CP3_ALWAYS_INLINE __forceinline\n"
    "#elif defined(__clang__) || defined(__GNUC__)\n"
    // Attribute ONLY, no `inline` keyword: the forward declaration is
    // shared with the generated header and stays a plain declaration,
    // so a cross-TU caller links against this definition's ordinary
    // external copy instead of an undefined inline reference. Same-TU
    // callers still see the body and inline.
    "#define CP3_ALWAYS_INLINE __attribute__((always_inline))\n"
    "#else\n"
    "#define CP3_ALWAYS_INLINE\n"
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
// member expression except an unbound `Math.*` call root, and no index
// expression except a plain scalar-array read in always-inline mode
// (`scalarArrayIndexOk` below; pure mode keeps rejecting it, because the
// bounds panic of the read is exactly what the pure verdict excludes);
// nest no function, arrow, class or enum; and call nothing except unbound
// `Math.*` members and the unshadowed `parseTo` scalar-conversion builtin
// on a single numeric argument (the spectral-norm `A(i, j)` shape:
// `const den = ...; return 1.0 / parseTo<f64>(den)`). Everything else - other
// globals read or written, `this`, member reads, spreads, weak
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
            case NodeKind::ThrowStatement:
            case NodeKind::TryStatement:
            case NodeKind::ForOfStatement:
            case NodeKind::ForInStatement:
            case NodeKind::SpreadElement:
            case NodeKind::WeakExpr:
                reject = true;
                return true;
            case NodeKind::IndexExpr: {
                // Plain scalar-array reads only (see scalarArrayIndexOk);
                // every other index form keeps the wholesale rejection.
                if (!scalarArrayIndexOk(
                        static_cast<const IndexExpr&>(node))) {
                    reject = true;
                    return true;
                }
                break;
            }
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
        return base.kind == TypeKind::F64 ||
               base.kind == TypeKind::Native;
    }

    // Plain scalar-array index admission (always-inline mode only): a
    // non-optional `recv[i]` read whose receiver is a plain identifier
    // bound to one of this function's parameters or locals with binding
    // type `Array<E>`, `E` a representable scalar (number/native/boolean/
    // string, a literal element type widened to its base). The emitted
    // `arrayAt` keeps its bounds panic identical inline or outlined, so
    // inlining is layout-only here and lets call-site cloners see the
    // read; pure mode never admits it (that panic is exactly what the
    // pure verdict must exclude). Snapshot receivers need no exclusion:
    // the read spells the same `arrayAt` either way and snapshot dispatch
    // keys on the call-site receiver binding, not this parameter/local.
    // The index itself must be plain (`plainIndexExprOk`).
    bool scalarArrayIndexOk(const IndexExpr& ix) const {
        if (pureMode_ || ix.optional || !ix.object || !ix.index ||
            ix.object->kind != NodeKind::Identifier) {
            return false;
        }
        const auto& recv = static_cast<const Identifier&>(*ix.object);
        const auto binding = alwaysInlineBindingOf(sema_, recv.nodeId);
        if (!binding || (paramBindings_.count(*binding) == 0 &&
                         localBindings_.count(*binding) == 0)) {
            return false;
        }
        // The binding's declared type (the same symbols table
        // pureBindingOk reads); the receiver node's own type is the
        // fallback only when the binding has no symbol entry at all.
        const Type* recvType = nullptr;
        if (const auto sym = sema_.symbols.find(*binding);
            sym != sema_.symbols.end()) {
            recvType = &sym->second.type;
        } else {
            recvType = sema_.typeOf(recv.nodeId);
        }
        if (recvType == nullptr || recvType->kind != TypeKind::Array ||
            recvType->parts.empty()) {
            return false;
        }
        const Type& elem = recvType->parts.front();
        const Type base = elem.isLiteral() ? elem.literalBaseType() : elem;
        if (base.kind != TypeKind::F64 && base.kind != TypeKind::Native &&
            base.kind != TypeKind::Boolean && base.kind != TypeKind::String) {
            return false;
        }
        return classify(base).representable &&
               plainIndexExprOk(ix.index.get());
    }

    // The plain index expressions of scalarArrayIndexOk: identifiers over
    // this frame's parameters and locals (narrower than readIdentifier,
    // which also admits numeric module consts), numeric literals, and
    // unary/binary combinations of those. Everything else rejects: any
    // call (even an otherwise admitted Math/parseTo call), any write
    // (`++`, assignment, ...), member or nested index reads, conditionals
    // and logicals, and every other literal/node kind. The walk still
    // re-checks every node it descends into, so this is a gate on top of
    // the scan's own purity machinery, not a replacement for it.
    bool plainIndexExprOk(const Expr* e) const {
        if (e == nullptr) return false;
        switch (e->kind) {
            case NodeKind::Identifier: {
                const auto binding = alwaysInlineBindingOf(sema_, e->nodeId);
                return binding && (paramBindings_.count(*binding) != 0 ||
                                   localBindings_.count(*binding) != 0);
            }
            case NodeKind::NumberLiteral:
                return true;
            case NodeKind::UnaryExpr: {
                const auto& unary = static_cast<const UnaryExpr&>(*e);
                return (unary.op == UnaryOp::Negate ||
                        unary.op == UnaryOp::Plus ||
                        unary.op == UnaryOp::BitNot) &&
                       plainIndexExprOk(unary.operand.get());
            }
            case NodeKind::BinaryExpr: {
                const auto& binary = static_cast<const BinaryExpr&>(*e);
                // Arithmetic/bitwise operators only: comparisons, equality,
                // `in` and `instanceof` yield non-index values and reject.
                switch (binary.op) {
                    case BinaryOp::Add:
                    case BinaryOp::Subtract:
                    case BinaryOp::Multiply:
                    case BinaryOp::Divide:
                    case BinaryOp::Modulo:
                    case BinaryOp::Power:
                    case BinaryOp::BitAnd:
                    case BinaryOp::BitOr:
                    case BinaryOp::BitXor:
                    case BinaryOp::ShiftLeft:
                    case BinaryOp::ShiftRight:
                    case BinaryOp::UnsignedShiftRight:
                        break;
                    default:
                        return false;
                }
                return plainIndexExprOk(binary.left.get()) &&
                       plainIndexExprOk(binary.right.get());
            }
            default:
                return false;
        }
    }

    // Pure-mode type gate: `number`/`boolean`/`f64` only - the spellings
    // whose every operator lowering in this body is a direct double/bool
    // operation (or a verified-pure helper, see pureCallOk), never a
    // checked-integer helper, an allocation, or a coercion that can throw.
    bool pureTypeOk(const Type& t) const {
        const Type base = t.isLiteral() ? t.literalBaseType() : t;
        return base.kind == TypeKind::F64 ||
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
        return base.kind == TypeKind::F64 ||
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

// -----------------------------------------------------------------------------
// Callback monomorphization admission (see addFunction's population block).
//
// A top-level function with a function-typed parameter normally spells that
// parameter `std::function<...>` (by value), so every call through it inside
// the body is an indirect call. When EVERY call site in the unit supplies
// the parameter from an inline arrow, or forwards another admitted
// parameter of the directly enclosing function (recursion and comparator
// forwarding included), the parameter can instead be a deduced template
// parameter (`template <typename cp3_T<i>> ... f(cp3_T<i> cmp)`): the
// call site deduces the arrow's closure type and the body calls it
// directly, inlinable. Admission is whole-unit and fail-closed: any other
// origin (variable, member, import, returned closure, spread, missing
// argument), any other use of the parameter (stored, returned, written,
// compared, merely read, used from a nested frame), any use of the host
// function as a value (anything but a direct callee), or any reference the
// walk cannot see (a class body, an `as`/`!` wrapper, a type query -
// detected through sema's resolvedBindings table, whose every reference
// must appear in the walk's seen set) disqualifies the parameter (host
// misuse disqualifies every parameter of the host). A greatest fixed
// point removes forwarders whose target fell out; a least fixed point
// then keeps only parameters grounded in at least one inline arrow, so a
// pure forwarding cycle with no inline origin stays `std::function`.
// -----------------------------------------------------------------------------

struct MonoCandidate {
    std::uint32_t host = 0;    // FunctionDeclaration nodeId
    std::size_t index = 0;     // parameter position
    std::uint32_t param = 0;   // Parameter nodeId (its sema binding)
    std::size_t arity = 0;     // function type's parameter count
    std::string hostName;
};

struct MonoCallSite {
    const CallExpr* call = nullptr;
    std::uint32_t frame = 0;   // enclosing frame nodeId (0 at top level)
};

struct MonoRefSite {
    std::uint32_t node = 0;
    std::uint32_t binding = 0;
    bool hasBinding = false;
    bool write = false;
    std::string name;
    std::uint32_t frame = 0;
};

class MonoCallbackWalk final : public detail::StructuralWalk {
public:
    explicit MonoCallbackWalk(const SemaResult& sema) : sema_(sema) {}

    std::vector<MonoCallSite> calls;
    std::vector<MonoRefSite> refs;
    std::unordered_set<std::uint32_t> seen;

protected:
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::CallExpr) {
            calls.push_back(MonoCallSite{&static_cast<const CallExpr&>(node), frame()});
        }
        return false;
    }
    void readIdentifier(const Identifier& id) override { record(id, false); }
    void writeIdentifier(const Identifier& id) override { record(id, true); }
    void enterFrame(const Node& node, const ParamList*) override {
        frames_.push_back(node.nodeId);
    }
    void leaveFrame() override {
        if (!frames_.empty()) frames_.pop_back();
    }

private:
    std::uint32_t frame() const { return frames_.empty() ? 0 : frames_.back(); }
    void record(const Identifier& id, bool write) {
        seen.insert(id.nodeId);
        MonoRefSite ref;
        ref.node = id.nodeId;
        ref.write = write;
        ref.name = id.name;
        ref.frame = frame();
        if (auto it = sema_.resolvedBindings.find(id.nodeId);
            it != sema_.resolvedBindings.end()) {
            ref.hasBinding = true;
            ref.binding = it->second;
        }
        refs.push_back(std::move(ref));
    }

    const SemaResult& sema_;
    std::vector<std::uint32_t> frames_;
};

// An inline arrow that may become a deduced template argument: not async,
// not generic, no rest/ref/optional/defaulted parameters, arity equal to
// the host parameter's function arity, and every parameter type concretely
// spellable (an unannotated parameter sema left unknown is still fixed by
// the expected function type at the call site, so it passes on the host
// part's representability, which admission already proved).
bool monoArrowAdmissible(const ArrowFunction& a, const SemaResult& sema,
                         std::size_t arity) {
    if (a.isAsync || !a.typeParams.empty() || a.params.size() != arity) {
        return false;
    }
    const auto it = sema.functions.find(a.nodeId);
    if (it == sema.functions.end() || it->second.paramTypes.size() < arity) {
        return false;
    }
    for (std::size_t i = 0; i < arity; ++i) {
        const Parameter* p = a.params[i].get();
        if (!p || p->isRest || p->isRef || p->optional ||
            p->defaultValue) {
            return false;
        }
        const Type& t = it->second.paramTypes[i];
        if (t.isUnknown() || t.isError()) {
            if (p->type) return false;
            continue;
        }
        const CppInfo ci = classify(t);
        if (!ci.representable || ci.shape == Shape::Void) return false;
    }
    return true;
}

std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>>
admitMonoCallbacks(const SemaResult& sema, const Program& program,
                   const std::vector<MonoCandidate>& prelim) {
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>> out;
    if (prelim.empty()) return out;
    const std::size_t count = prelim.size();

    std::unordered_map<std::uint32_t, std::size_t> byParam;
    std::unordered_map<std::uint64_t, std::size_t> byHostIndex;
    std::unordered_map<std::uint32_t, std::string> hostNames;
    std::unordered_set<std::uint32_t> hosts;
    for (std::size_t idx = 0; idx < count; ++idx) {
        const MonoCandidate& c = prelim[idx];
        byParam[c.param] = idx;
        byHostIndex[(static_cast<std::uint64_t>(c.host) << 32) | c.index] = idx;
        hostNames.try_emplace(c.host, c.hostName);
        hosts.insert(c.host);
    }

    MonoCallbackWalk walk(sema);
    for (const auto& stmtPtr : program.body) {
        if (stmtPtr) walk.walk(*stmtPtr);
    }

    std::unordered_map<std::uint32_t, const CallExpr*> calleeCall;
    std::unordered_map<std::uint32_t, std::uint32_t> callFrame;
    std::unordered_map<std::uint32_t, std::uint32_t> callHost;
    std::unordered_map<std::uint32_t, std::vector<MonoCallSite>> callsByHost;
    std::unordered_map<std::uint32_t, std::pair<const CallExpr*, std::size_t>> argUse;
    for (const MonoCallSite& site : walk.calls) {
        const CallExpr& call = *site.call;
        callFrame[call.nodeId] = site.frame;
        for (std::size_t pos = 0; pos < call.arguments.size(); ++pos) {
            const Expr* arg = call.arguments[pos].get();
            if (arg && arg->kind == NodeKind::Identifier) {
                argUse.emplace(arg->nodeId,
                               std::pair<const CallExpr*, std::size_t>{site.call, pos});
            }
        }
        if (!call.callee || call.callee->kind != NodeKind::Identifier) continue;
        const Identifier& callee = static_cast<const Identifier&>(*call.callee);
        calleeCall.emplace(callee.nodeId, site.call);
        const auto bit = sema.resolvedBindings.find(callee.nodeId);
        if (bit != sema.resolvedBindings.end() && hosts.count(bit->second) != 0) {
            callsByHost[bit->second].push_back(site);
            callHost.emplace(call.nodeId, bit->second);
        }
    }
    std::unordered_map<std::uint32_t, std::vector<const MonoRefSite*>> refsByBinding;
    for (const MonoRefSite& ref : walk.refs) {
        if (ref.hasBinding) refsByBinding[ref.binding].push_back(&ref);
    }

    std::vector<char> active(count, 1);
    const auto kill = [&active](std::size_t idx) -> bool {
        if (!active[idx]) return false;
        active[idx] = 0;
        return true;
    };

    // Host misuse and walk-invisible references are absolute: compute them
    // once, before the fixed point.
    std::unordered_set<std::uint32_t> badHosts;
    for (const MonoRefSite& ref : walk.refs) {
        if (ref.hasBinding && hosts.count(ref.binding) != 0) {
            bool ok = !ref.write;
            if (ok) {
                const auto cit = calleeCall.find(ref.node);
                ok = cit != calleeCall.end() && !cit->second->optional &&
                     cit->second->typeArgs.empty();
            }
            if (!ok) badHosts.insert(ref.binding);
        } else if (!ref.hasBinding) {
            for (const auto& entry : hostNames) {
                if (ref.name == entry.second) badHosts.insert(entry.first);
            }
        }
    }
    for (const auto& entry : callsByHost) {
        for (const MonoCallSite& site : entry.second) {
            if (site.call->optional || !site.call->typeArgs.empty()) {
                badHosts.insert(entry.first);
            }
        }
    }
    for (const auto& entry : sema.resolvedBindings) {
        if (walk.seen.count(entry.first) != 0) continue;
        if (hosts.count(entry.second) != 0) {
            badHosts.insert(entry.second);
        } else if (const auto pit = byParam.find(entry.second);
                   pit != byParam.end()) {
            kill(pit->second);
        }
    }
    for (std::size_t idx = 0; idx < count; ++idx) {
        if (badHosts.count(prelim[idx].host) != 0) kill(idx);
    }

    const auto hasSpread = [](const CallExpr& call) -> bool {
        for (const auto& arg : call.arguments) {
            if (arg && arg->kind == NodeKind::SpreadElement) return true;
        }
        return false;
    };

    // Greatest fixed point: a parameter survives only while every origin
    // is an admissible inline arrow or a forwarding identifier of a
    // surviving parameter used in that parameter's own frame, and every
    // use is a direct call in its own frame or such a forwarding.
    bool changed = true;
    while (changed) {
        changed = false;
        for (std::size_t idx = 0; idx < count; ++idx) {
            if (!active[idx]) continue;
            const MonoCandidate& cand = prelim[idx];
            bool bad = false;
            const auto rit = refsByBinding.find(cand.param);
            if (rit != refsByBinding.end()) {
                for (const MonoRefSite* refp : rit->second) {
                    const MonoRefSite& ref = *refp;
                    if (ref.write) {
                        bad = true;
                        break;
                    }
                    bool ok = false;
                    if (const auto cit = calleeCall.find(ref.node);
                        cit != calleeCall.end() && ref.frame == cand.host &&
                        !cit->second->optional && cit->second->typeArgs.empty()) {
                        ok = true;
                    }
                    if (!ok) {
                        if (const auto ait = argUse.find(ref.node);
                            ait != argUse.end()) {
                            const CallExpr& call = *ait->second.first;
                            const auto hit = callHost.find(call.nodeId);
                            const auto fit = callFrame.find(call.nodeId);
                            if (hit != callHost.end() && fit != callFrame.end() &&
                                fit->second == cand.host && !call.optional &&
                                call.typeArgs.empty()) {
                                const std::uint64_t key =
                                    (static_cast<std::uint64_t>(hit->second) << 32) |
                                    ait->second.second;
                                const auto tit = byHostIndex.find(key);
                                if (tit != byHostIndex.end() && active[tit->second]) {
                                    ok = true;
                                }
                            }
                        }
                    }
                    if (!ok) {
                        bad = true;
                        break;
                    }
                }
            }
            if (!bad) {
                const auto cit = callsByHost.find(cand.host);
                if (cit != callsByHost.end()) {
                    for (const MonoCallSite& site : cit->second) {
                        const CallExpr& call = *site.call;
                        if (call.optional || !call.typeArgs.empty() ||
                            hasSpread(call) || call.arguments.size() <= cand.index) {
                            bad = true;
                            break;
                        }
                        const Expr* arg = call.arguments[cand.index].get();
                        if (!arg) {
                            bad = true;
                            break;
                        }
                        if (arg->kind == NodeKind::ArrowFunction) {
                            if (!monoArrowAdmissible(
                                    static_cast<const ArrowFunction&>(*arg), sema,
                                    cand.arity)) {
                                bad = true;
                                break;
                            }
                        } else if (arg->kind == NodeKind::Identifier) {
                            const auto bit =
                                sema.resolvedBindings.find(arg->nodeId);
                            const auto qit =
                                bit == sema.resolvedBindings.end()
                                    ? byParam.end()
                                    : byParam.find(bit->second);
                            if (qit == byParam.end() || !active[qit->second] ||
                                site.frame != prelim[qit->second].host) {
                                bad = true;
                                break;
                            }
                        } else {
                            bad = true;
                            break;
                        }
                    }
                }
            }
            if (bad && kill(idx)) changed = true;
        }
    }

    // Least fixed point grounding: a survivor must be reachable from an
    // inline arrow through forwarding calls (recursion alone, with no
    // ultimate inline origin, is not enough).
    std::vector<char> grounded(count, 0);
    bool groundedChanged = true;
    while (groundedChanged) {
        groundedChanged = false;
        for (std::size_t idx = 0; idx < count; ++idx) {
            if (!active[idx] || grounded[idx]) continue;
            const MonoCandidate& cand = prelim[idx];
            const auto cit = callsByHost.find(cand.host);
            if (cit == callsByHost.end()) continue;
            for (const MonoCallSite& site : cit->second) {
                const CallExpr& call = *site.call;
                if (call.optional || !call.typeArgs.empty() || hasSpread(call) ||
                    call.arguments.size() <= cand.index) {
                    continue;
                }
                const Expr* arg = call.arguments[cand.index].get();
                if (!arg) continue;
                bool now = false;
                if (arg->kind == NodeKind::ArrowFunction) {
                    now = monoArrowAdmissible(
                        static_cast<const ArrowFunction&>(*arg), sema, cand.arity);
                } else if (arg->kind == NodeKind::Identifier) {
                    const auto bit = sema.resolvedBindings.find(arg->nodeId);
                    if (bit != sema.resolvedBindings.end()) {
                        const auto qit = byParam.find(bit->second);
                        now = qit != byParam.end() && grounded[qit->second] &&
                              site.frame == prelim[qit->second].host;
                    }
                }
                if (now) {
                    grounded[idx] = 1;
                    groundedChanged = true;
                    break;
                }
            }
        }
    }

    for (std::size_t idx = 0; idx < count; ++idx) {
        if (active[idx] && grounded[idx]) {
            out[prelim[idx].host].insert(prelim[idx].param);
        }
    }
    return out;
}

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
//
// The same set also carries proven field-read declarators
// (`const child = node.left`, support/core/array_refs.cpp): those spell
// `const <binding type>& name = <ordinary field-read text>`, where the
// initializer is exactly the text the copying declarator would emit for
// the member read (`emitModelMember` via `expr`) — receiver narrowing
// included (`(*(node))->left`, `(field).value()` for a member-narrowed
// read, `(recv).field` for a non-owning receiver). The guards below
// re-derive that the read is a plain instance field storage (not a
// method, getter, weak/auto-weak or static member, whose emission is a
// lambda, a call or a temporary) and that the field storage type is
// exactly the binding type, so the reference binds the same slot the
// copy would read. `declaratorText` reaches this helper only under
// `!intOn()`, the same gate as the index lane.
//
// The same set also carries proven identifier-alias declarators
// (`const n = node`, support/core/array_refs.cpp): those spell
// `const <binding type>& name = <ordinary identifier text>`, where the
// initializer is exactly the text the copying declarator would emit
// for the source read. The guards below re-derive that the source
// resolves to a different, non-cell binding whose recorded storage
// type spells exactly the binding type (a cell read spells `get()`, a
// narrowed optional source still stores `OptionalHandle<H>` under a
// bare slot read, and a narrow-to-u8 source stores `Array<uint8_t>`
// under the cp3 element spelling — all keep the copying form), and
// that a declared type is exactly the binding type. The slot-stability
// and lifetime proof itself lives in support/core/array_refs.cpp.
std::string Generator::arrayRefDeclText(const VariableDeclarator& d,
                                        const std::string& name) {
    if (arrayRefDecls_.count(d.nodeId) == 0) return std::string();
    if (d.init && d.init->kind == NodeKind::MemberExpr) {
        const auto& m = static_cast<const MemberExpr&>(*d.init);
        if (m.optional || !m.object ||
            m.object->kind != NodeKind::Identifier) {
            return std::string();
        }
        const auto& rootId = static_cast<const Identifier&>(*m.object);
        const auto rootBindingIt =
            sema_.resolvedBindings.find(rootId.nodeId);
        if (rootBindingIt == sema_.resolvedBindings.end()) {
            return std::string();
        }
        const std::uint32_t rootBinding = rootBindingIt->second;
        const CppInfo ci = bindingCpp(d);
        if (!admissibleFieldRefElement(ci)) return std::string();
        // A declared type is admitted only when it is exactly the
        // binding type (the array-lane rule): only then does the
        // annotation spell identically to the inferred binding.
        if (d.type) {
            std::optional<Type> announced = typeOfNode(*d.type);
            if (!announced) announced = resolvedBindingType(d);
            if (!announced || announced->isUnknown() ||
                announced->isError() || *announced != ci.type) {
                return std::string();
            }
        }
        // A shared cell is read through `get()`; neither the candidate
        // nor the root may spell that way. The root's cell-ness is
        // proved by binding identity, never by a name lookup that
        // passes on a miss: the use is resolved above to its sema
        // binding id, and a missing symbol record, a canonical name
        // other than the use spelling (the name-keyed environment
        // lookup cannot then be trusted to denote this binding), a
        // current-frame cell, a missing environment entry, or an
        // env cell each keep the copying spelling - a reference
        // bound through `get()` would bind the temporary copy.
        if (isCell(name)) return std::string();
        const auto ownerSym = sema_.symbols.find(rootBinding);
        if (ownerSym == sema_.symbols.end() ||
            ownerSym->second.name != rootId.name || isCell(rootId.name)) {
            return std::string();
        }
        const auto owner = lookup(ownerSym->second.name);
        if (!owner || owner->cell) return std::string();
        // The receiver must narrow exactly as the ordinary member read
        // requires (an un-narrowed optional receiver keeps the copying
        // form, which reports the may-be-null error at the use site).
        const auto narrowed = narrowedModelReceiver(m);
        if (!narrowed) return std::string();
        const ClassModel* cm = classModelOf(stripNullish(narrowed->rt));
        if (cm == nullptr) return std::string();
        const ClassMemberModel* mem =
            findClassMemberChain(*cm, m.property, nullptr);
        // A plain data field is the member whose slot the bare read
        // binds: a declared property (or a constructor parameter
        // property), never an accessor or method of the same name. A
        // setter-only accessor with no such field has no slot a
        // reference could bind - its `memberStorageType` is the
        // setter's parameter type, which can coincidentally spell
        // the binding type - so it rejects alongside the getter
        // case below; a setter over a plain field does not affect
        // the read and keeps the reference spelling.
        const bool plainDataField =
            mem != nullptr && mem->accessor == nullptr &&
            (mem->field != nullptr || mem->parameterProperty != nullptr);
        if (mem == nullptr || mem->isMethod || mem->isStatic ||
            mem->isWeak || isAutoWeakField(sema_, *cm, mem->name) ||
            findClassAccessor(*cm, m.property, true) != nullptr ||
            (findClassAccessor(*cm, m.property, false) != nullptr &&
             !plainDataField)) {
            return std::string();
        }
        // The field storage must spell exactly the binding type: a bare
        // read binds the slot (`(recv)->field` / `(recv).field`), and a
        // member-narrowed read binds the held handle the `.value()`
        // spelling returns. Anything else is a different C++ type than
        // the ordinary declarator spells.
        const Type storage = memberStorageType(*mem);
        const CppInfo sci = classify(storage);
        bool storageMatches = sci.representable && sci.cpp == ci.cpp &&
                              sci.shape == ci.shape;
        if (!storageMatches && sci.representable &&
            (sci.shape == Shape::Optional || sci.shape == Shape::Maybe)) {
            if (const Type* narrowedType = sema_.typeOf(m.nodeId);
                narrowedType != nullptr && !narrowedType->isUnknown() &&
                !narrowedType->isError() && !narrowedType->isNullish() &&
                !narrowedType->isNullable() && !narrowedType->isUnion() &&
                stripNullish(storage) == *narrowedType) {
                const CppInfo inner = classify(stripNullish(storage));
                storageMatches = inner.representable &&
                                 inner.cpp == ci.cpp &&
                                 inner.shape == ci.shape;
            }
        }
        if (!storageMatches) return std::string();
        // The initializer text is the ordinary field-read emission,
        // verbatim (expected-type context included, as in
        // declaratorText).
        const std::optional<Type> savedExpected = expected_;
        if (!ci.type.isUnknown() && !ci.type.isError()) {
            expected_ = ci.type;
        }
        const std::string initText = expr(*d.init);
        expected_ = savedExpected;
        if (initText.empty() || initText == "0.0") return std::string();
        return "const " + ci.cpp + "& " + name + " = " + initText;
    }
    if (d.init && d.init->kind == NodeKind::Identifier) {
        const auto& srcId = static_cast<const Identifier&>(*d.init);
        if (!d.id || d.id->kind != NodeKind::Identifier) {
            return std::string();
        }
        // A same-named source would spell the candidate's own name in
        // its initializer, denoting the binding being declared in C++.
        if (srcId.name ==
            static_cast<const Identifier&>(*d.id).name) {
            return std::string();
        }
        const auto srcBinding = sema_.resolvedBindings.find(srcId.nodeId);
        if (srcBinding == sema_.resolvedBindings.end() ||
            srcBinding->second == d.nodeId) {
            return std::string();
        }
        // An ordinary borrowed (T&) parameter source spells `T&`:
        // `const Ref<T>& q = p` would be ill-typed. The proof-side
        // admission rejects it too; mirror fail-closed here.
        // Identity-borrowed parameters spell `const Ref<T>&`.
        if (nonOwningParamDecls_.count(srcBinding->second) != 0 &&
            identityBorrowParamDecls_.count(srcBinding->second) == 0) {
            return std::string();
        }
        const CppInfo ci = bindingCpp(d);
        if (!admissibleFieldRefElement(ci)) return std::string();
        // A declared type is admitted only when it is exactly the
        // binding type (the field-lane rule).
        if (d.type) {
            std::optional<Type> announced = typeOfNode(*d.type);
            if (!announced) announced = resolvedBindingType(d);
            if (!announced || announced->isUnknown() ||
                announced->isError() || *announced != ci.type) {
                return std::string();
            }
        }
        // A narrow-to-u8 source stores `Array<std::uint8_t>` under the
        // cp3 element spelling (the index-lane guard); neither binding
        // may spell that way here.
        if (narrowU8ArrayDecls_.count(srcBinding->second) != 0 ||
            narrowU8ArrayDecls_.count(d.nodeId) != 0) {
            return std::string();
        }
        // A cell is read through `get()` (a temporary copy), and the
        // source slot's recorded storage type must spell exactly the
        // binding type: a bare identifier read returns the slot as-is,
        // so a narrowed optional source (storage `OptionalHandle<H>`,
        // binding type the held handle) or any other spelling drift
        // keeps the copying form. An unresolvable source (an import or
        // a function name) has no proven slot.
        if (isCell(name)) return std::string();
        const auto src = lookup(srcId.name);
        if (!src || src->cell) return std::string();
        const CppInfo sci = classify(src->type);
        if (!sci.representable || sci.cpp != ci.cpp ||
            sci.shape != ci.shape) {
            return std::string();
        }
        // The initializer text is the ordinary identifier emission,
        // verbatim (expected-type context included, as in
        // declaratorText).
        const std::optional<Type> savedExpected = expected_;
        if (!ci.type.isUnknown() && !ci.type.isError()) {
            expected_ = ci.type;
        }
        const std::string initText = expr(*d.init);
        expected_ = savedExpected;
        if (initText.empty() || initText == "0.0" || initText == name) {
            return std::string();
        }
        return "const " + ci.cpp + "& " + name + " = " + initText;
    }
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
    // The owner's cell-ness is proved by binding identity (the
    // field-lane rule above): a missing symbol record, a canonical
    // name other than the use spelling, a current-frame cell, a
    // missing environment entry, or an env cell keeps the owning
    // form -- a name lookup that passes on a miss would bind a view
    // through `get()` over possibly-reseated storage.
    const auto ownerSym = sema_.symbols.find(ownerBinding->second);
    if (ownerSym == sema_.symbols.end() ||
        ownerSym->second.name != recvId.name || isCell(recvId.name)) {
        return std::string();
    }
    const auto owner = lookup(ownerSym->second.name);
    if (!owner || owner->cell) return std::string();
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
    // Callback monomorphization admission, computed once per unit (see
    // admitMonoCallbacks above): preliminary candidates are the non-async,
    // non-generic, non-exported top-level functions whose templatePrefix is
    // empty (no type parameters, no untyped/rest-untyped parameter - the
    // existing template machinery keeps those byte-for-byte) and whose
    // return type has a plain spelling, restricted to plain-identifier,
    // non-ref, non-optional, non-defaulted, non-rest parameters whose type
    // classifies as a representable `std::function` (a Listener-shaped
    // parameter stays boxed). The whole-unit verdict lands in
    // `monoCallbackParams_`, stamped with this unit's program; a stamp
    // mismatch (a reused Generator, or a pattern-side read before the first
    // addFunction of a unit) reads as no admission. Whole-program and
    // worker units are excluded outright: a host there can be called from
    // another unit, which no unit-local scan can see.
    if (monoCallbackProgram_ != currentProgram_) {
        monoCallbackProgram_ = currentProgram_;
        monoCallbackParams_.clear();
        if (currentProgram_ != nullptr && !programMode_ && !workerModule_) {
            const Program& program = *currentProgram_;
            std::unordered_set<std::string> exportedNames;
            std::unordered_set<std::uint32_t> wrappedHosts;
            std::unordered_map<std::string, std::size_t> topNameCounts;
            const auto topFunction = [](const Stmt& s) -> const FunctionDeclaration* {
                if (s.kind == NodeKind::FunctionDeclaration) {
                    return &static_cast<const FunctionDeclaration&>(s);
                }
                if (s.kind == NodeKind::ExportDeclaration) {
                    const auto& ed = static_cast<const ExportDeclaration&>(s);
                    if (ed.declaration &&
                        ed.declaration->kind == NodeKind::FunctionDeclaration) {
                        return &static_cast<const FunctionDeclaration&>(
                            *ed.declaration);
                    }
                }
                return nullptr;
            };
            for (const auto& stmtPtr : program.body) {
                if (!stmtPtr) continue;
                if (const FunctionDeclaration* topFd = topFunction(*stmtPtr)) {
                    ++topNameCounts[topFd->name];
                    if (stmtPtr->kind == NodeKind::ExportDeclaration) {
                        wrappedHosts.insert(topFd->nodeId);
                    }
                }
                if (stmtPtr->kind == NodeKind::ExportDeclaration) {
                    const auto& ed = static_cast<const ExportDeclaration&>(*stmtPtr);
                    for (const auto& spec : ed.specifiers) {
                        if (!spec) continue;
                        if (!spec->local.empty()) exportedNames.insert(spec->local);
                        if (!spec->exported.empty()) {
                            exportedNames.insert(spec->exported);
                        }
                    }
                    if (ed.defaultExpr &&
                        ed.defaultExpr->kind == NodeKind::Identifier) {
                        exportedNames.insert(
                            static_cast<const Identifier&>(*ed.defaultExpr).name);
                    }
                }
            }
            std::vector<MonoCandidate> prelim;
            for (const auto& stmtPtr : program.body) {
                if (!stmtPtr) continue;
                const FunctionDeclaration* topFd = topFunction(*stmtPtr);
                if (!topFd) continue;
                if (!topFd->body || topFd->isAsync || topFd->isExported ||
                    wrappedHosts.count(topFd->nodeId) != 0 ||
                    exportedNames.count(topFd->name) != 0 ||
                    topNameCounts[topFd->name] > 1 || !topFd->typeParams.empty() ||
                    !templatePrefix(*topFd).empty()) {
                    continue;
                }
                const std::optional<Type> retType = returnValueType(*topFd);
                if (!retType || !classify(*retType).representable) continue;
                bool hostOk = true;
                for (const auto& p : topFd->params) {
                    if (!p) hostOk = false;
                }
                if (!hostOk) continue;
                for (std::size_t i = 0; i < topFd->params.size(); ++i) {
                    const Parameter& p = *topFd->params[i];
                    if (p.isRest || p.isRef || p.optional || p.defaultValue) {
                        continue;
                    }
                    if (!parameterIdentifier(p)) continue;
                    const std::optional<Type> pt = parameterType(p, *topFd, i);
                    if (!pt || pt->kind != TypeKind::Function || pt->parts.empty()) {
                        continue;
                    }
                    const CppInfo ci = classify(*pt);
                    if (!ci.representable || ci.shape != Shape::Function) continue;
                    prelim.push_back(MonoCandidate{topFd->nodeId, i, p.nodeId,
                                                   pt->parts.size() - 1, topFd->name});
                }
            }
            monoCallbackParams_ = admitMonoCallbacks(sema_, program, prelim);
        }
    }
    if (fd.isAsync) {
        // spec §14: `async function f(): T` is a coroutine returning
        // `Promise<T>`; the loop must be driven before the process exits so its
        // continuations (and any rejection report) run.
        needsEventLoop_ = true;
    }
    // Real C++ function templates (spec §16): every signature line carries the
    // `template <typename T, ...>` prefix (support/generic.cpp). An admitted
    // monomorphized callback parameter adds its own deduced template
    // parameter (`cp3_T<index>`, the untyped-parameter spelling, spelled by
    // parameterText in emit/patterns.cpp); admission requires the ordinary
    // prefix to be empty, so the two never combine - a non-empty ordinary
    // prefix drops the verdict and keeps the existing emission (fail
    // closed, both spellings in agreement).
    const std::string prefix = [&]() -> std::string {
        std::string base = templatePrefix(fd);
        auto hit = monoCallbackParams_.find(fd.nodeId);
        if (hit == monoCallbackParams_.end() || hit->second.empty()) return base;
        if (!base.empty()) {
            monoCallbackParams_.erase(hit);
            return base;
        }
        std::string out = "template <";
        bool first = true;
        for (std::size_t i = 0; i < fd.params.size(); ++i) {
            if (!fd.params[i] || hit->second.count(fd.params[i]->nodeId) == 0) {
                continue;
            }
            if (!first) out += ", ";
            out += "typename " + untypedParamTemplate(i);
            first = false;
        }
        return out + "> ";
    }();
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
    // The macro carries the always_inline attribute WITHOUT the inline
    // keyword for the same reason in reverse: an inline-keyword definition
    // whose declaration is shared plain emits no external copy, and a
    // cross-TU caller then fails to link (default_import_local).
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
