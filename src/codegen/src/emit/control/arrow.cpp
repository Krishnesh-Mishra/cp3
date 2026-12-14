// =============================================================================
// src/codegen/src/emit/arrow.cpp - the arrow function lowering (STYLE.md §8).
//
// `(a, b) => ...` lowers to a C++ lambda (`[&](A a, B b) -> R { ... }`): the
// parameter list comes from the annotation, then sema, then the type the
// surrounding context expects (a binding annotation, a call argument, a
// field), then the call context (a timer callback or a promise handler). An
// untyped parameter becomes a C++20 generic-lambda parameter, which keeps the
// emitted lambda valid without knowing the cp3 type.
//
// A rest parameter (`...rest: T[]`) lowers to ONE array parameter: the call
// site packs the trailing arguments into it, exactly as a declared function's
// rest parameter does (emit/patterns.cpp's parameterText).
//
// A destructuring parameter (`({ a, b }) => ...`) keeps the source value as the
// C++ parameter (the generated `cp3_param<i>`); the body prologue unpacks it
// (emit/closures.cpp's arrowBodyText).
//
// The lambda's return type comes from the annotation, then sema, then the
// expected function type; a `void` arrow stays deduced (which also covers a
// block body with a bare `return;`).
//
// An `async` arrow (DECISIONS D40) is a C++20 coroutine lambda: its signature
// is the runtime's `Promise<T>`, its body yields with `co_return`, and it
// captures by value - the coroutine frame outlives the call that started it,
// so a reference capture could dangle (emit/closures.cpp's arrowBodyText).
//
// A generic arrow (`<T,>(x: T) => x`, spec §16) lowers to a C++ generic
// lambda: its type parameters are the lambda's own template parameters, so
// C++ deduces them at the call site (`f(1)`) or takes them explicitly
// (`f.operator()<double>(1.0)`).
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "detail/class/structural_walk.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"
#include "detail/worker/worker.h"

namespace cp3 {

using namespace detail;

namespace {

// The identifier references of one arrow body, collected with the structural
// walk (detail/class/structural_walk.h - the walk the capture analysis in
// support/core/captures.cpp uses): reads and writes, including nested
// frames' bodies and parameter defaults. `unmodelled` flags the kinds that
// walk does not descend into but that can carry runtime references - a type
// assertion or non-null assertion wraps an expression, a local class or
// enum carries member bodies and initializers - where the walk stops and
// the caller falls back to whole-list by-value capture (fail-closed: a cell
// hidden in such a construct cannot be named in a selective capture list).
class ArrowRefScan;

void walkPatternDefaults(const Node& pattern, ArrowRefScan& scan);

class ArrowRefScan final : public detail::StructuralWalk {
public:
    std::unordered_set<std::string> names;
    bool unmodelled = false;

protected:
    bool onNode(const Node& n) override {
        switch (n.kind) {
            case NodeKind::AsExpr:
            case NodeKind::NonNullExpr:
            case NodeKind::ClassDeclaration:
            case NodeKind::EnumDeclaration:
                unmodelled = true;
                return true;  // stop the walk: the body is unclassified
            default:
                return false;
        }
    }

    void readIdentifier(const Identifier& id) override { names.insert(id.name); }
    void writeIdentifier(const Identifier& id) override { names.insert(id.name); }

    // A nested frame's parameter-pattern defaults belong to the enclosing
    // scope (visitFrame walks plain defaults but not pattern defaults), so
    // collect their references into this scan too. A fresh sub-scan keeps
    // the walk re-entrancy-free; `unmodelled` on it poisons this scan.
    void enterFrame(const Node&, const ParamList* params) override {
        if (!params) return;
        ArrowRefScan sub;
        for (const auto& p : *params) {
            if (p && p->name) walkPatternDefaults(*p->name, sub);
        }
        names.insert(sub.names.begin(), sub.names.end());
        if (sub.unmodelled) unmodelled = true;
    }
};

// The `= default` expressions inside a binding pattern (`AssignmentPattern`
// rights, at any nesting depth) plus computed object-pattern keys: the
// runtime references a destructuring-parameter prologue emits inside the
// lambda body. Mirrors collectPatternNames' recursion
// (support/type/structural_walk.cpp), collecting references instead of
// bound names; plain identifiers bind names and carry no default.
void walkPatternDefaults(const Node& pattern, ArrowRefScan& scan) {
    switch (pattern.kind) {
        case NodeKind::AssignmentPattern: {
            const auto& ap = static_cast<const AssignmentPattern&>(pattern);
            if (ap.right) scan.walk(*ap.right);
            if (ap.left) walkPatternDefaults(*ap.left, scan);
            return;
        }
        case NodeKind::ArrayPattern: {
            const auto& ap = static_cast<const ArrayPattern&>(pattern);
            for (const auto& el : ap.elements) {
                if (el) walkPatternDefaults(*el, scan);
            }
            if (ap.rest) walkPatternDefaults(*ap.rest, scan);
            return;
        }
        case NodeKind::ObjectPattern: {
            const auto& op = static_cast<const ObjectPattern&>(pattern);
            for (const auto& prop : op.properties) {
                if (!prop) continue;
                if (prop->computed && prop->key) scan.walk(*prop->key);
                if (prop->value) walkPatternDefaults(*prop->value, scan);
            }
            if (op.rest) walkPatternDefaults(*op.rest, scan);
            return;
        }
        case NodeKind::RestElement: {
            const auto& re = static_cast<const RestElement&>(pattern);
            if (re.argument) walkPatternDefaults(*re.argument, scan);
            return;
        }
        default:
            return;  // Identifier: binds a name, carries no default
    }
}

}  // namespace

// -----------------------------------------------------------------------------
// Arrow functions -> C++ lambdas
// -----------------------------------------------------------------------------

// A lambda parameter list: the annotation wins, then sema's parameter type,
// then the type the surrounding context expects (the expected function type
// on `expected_`), then the call context (a timer callback or a promise
// handler). An untyped parameter becomes a C++20 generic-lambda parameter,
// which keeps the emitted lambda valid without knowing the cp3 type.
//
// A destructuring parameter binds through its pattern (the body prologue
// unpacks `cp3_param<i>`), so it has no single C++ name here.
std::vector<std::string> Generator::arrowParamText(
    const ArrowFunction& a, const std::vector<std::string>& contextParams,
    const std::optional<Type>& expectedFn) {
    const auto fnIt = sema_.functions.find(a.nodeId);
    std::vector<std::string> params;
    params.reserve(a.params.size());
    for (std::size_t i = 0; i < a.params.size(); ++i) {
        const Parameter* p = a.params[i].get();
        if (!p) continue;
        std::string name = "cp3_param" + std::to_string(i);
        // A rest parameter binds through its `...rest` wrapper
        // (detail::parameterIdentifier), so the name is unwrapped here.
        const Identifier* id = detail::parameterIdentifier(*p);
        const bool named = id != nullptr;
        if (named) {
            name = mapIdent(id->name);
        }
        std::optional<Type> type;
        if (p->type) {
            if (auto t = typeOfNode(*p->type)) type = t;
        }
        if (!type && fnIt != sema_.functions.end() &&
            i < fnIt->second.paramTypes.size()) {
            type = fnIt->second.paramTypes[i];
        }
        if (!type && expectedFn && expectedFn->kind == TypeKind::Function &&
            i + 1 < expectedFn->parts.size()) {
            type = expectedFn->parts[i];
        }
        // `app.use`'s third parameter is represented as a callable in sema so
        // `next()` type-checks, but its native ABI is the network continuation
        // object, not the general-purpose `runtime::Listener`. The callback
        // context is authoritative for this compiler-owned parameter.
        if (!p->type && i < contextParams.size() &&
            contextParams[i] == "::cp3::runtime::network::Next") {
            type = Type::named(TypeKind::Object, "$network:Next");
        }
        if (p->isRest) checkRestParam(*p, i + 1 == a.params.size(), type);
        // An untyped parameter whose sema type is still `unknown` (or sema's
        // open `$ambient` object placeholder) takes the spelling the context
        // hands it. Leave any binding the context already declared
        // (parallel.reduce declares its accumulator as the init type) in place
        // instead of shadowing it with a placeholder.
        const bool placeholder =
            type && (type->isUnknown() || type->isError() ||
                     (type->kind == TypeKind::Object &&
                      type->name == "$ambient"));
        if (named && type && !placeholder) {
            declare(id->name, type);
        } else if (named) {
            // An untyped/placeholder parameter must still shadow an outer
            // module-scope binding of the same name: without a declaration
            // here, `lookup` falls through to the global and the body emits
            // `module::name` instead of the parameter (wrong value, or an
            // invalid qualified name inside a class field initializer). A
            // non-global binding the context already declared (the
            // parallel.reduce accumulator) stays authoritative.
            const auto existing = lookup(id->name);
            if (!existing || existing->global) {
                declare(id->name, type ? *type : Type::unknown());
            }
        }
        std::string cpp;
        if (type) {
            const CppInfo ci = classify(*type);
            if (ci.representable && ci.shape != Shape::Void) cpp = ci.cpp;
        }
        if (cpp.empty() && i < contextParams.size()) cpp = contextParams[i];
        params.push_back(cpp.empty() ? ("auto " + name) : (cpp + " " + name));
    }
    return params;
}

// The rest parameter's check: it collects the *trailing* arguments, so it has
// to be the last parameter (JS rejects the other order outright), and its
// element type has to be known - cp3 has no dynamic array (the language
// spec's rule). A failing check clears the type, so the parameter lowers to a
// generic one and the diagnostic stands.
void Generator::checkRestParam(const Parameter& p, bool last,
                                std::optional<Type>& type) {
    if (!last) {
        reportTypeError(p, "a rest parameter must be the last parameter");
        type.reset();
        return;
    }
    if (!type || type->kind != TypeKind::Array || type->parts.empty() ||
        type->parts.front().isUnknown()) {
        reportTypeError(p, "a rest parameter needs an element type "
                           "(e.g. `...rest: number[]`)");
        type.reset();
    }
}

// The cp3 type of the lambda's return value: the annotation, then sema, then
// the expected function type's return slot. `nullopt` for a void lambda (its
// C++ return type is deduced).
std::optional<Type> Generator::arrowReturnCpType(
    const ArrowFunction& a, const std::optional<Type>& expectedFn) {
    if (a.returnType) {
        if (auto annotated = typeOfNode(*a.returnType)) {
            return annotated->isVoid() ? std::nullopt : annotated;
        }
    }
    const auto it = sema_.functions.find(a.nodeId);
    if (it != sema_.functions.end()) {
        const Type& t = it->second.returnType;
        if (!t.isUnknown() && !t.isError() && !t.isVoid()) return t;
    }
    if (expectedFn && expectedFn->kind == TypeKind::Function &&
        !expectedFn->parts.empty()) {
        const Type& t = expectedFn->parts.back();
        if (!t.isUnknown() && !t.isError() && !t.isVoid()) return t;
    }
    return std::nullopt;
}

// The lambda's explicit return type, or "" to let C++ deduce it (a `void`
// arrow stays deduced, which also covers a block body with bare `return;`).
std::string Generator::arrowReturnType(const ArrowFunction& a,
                                       const std::optional<Type>& expectedFn) {
    if (auto t = arrowReturnCpType(a, expectedFn)) {
        const CppInfo ci = classify(*t);
        if (ci.representable && ci.shape != Shape::Void) return ci.cpp;
    }
    return std::string();
}

// The lambda's own template parameter list (`<typename T, typename U>`), "" for
// an ordinary arrow. A generic arrow (spec §16) is a C++ generic lambda: its
// type parameters are the lambda's own template parameters, so C++ deduces
// them at the call site - exactly like the untyped-parameter path, which
// makes the lambda generic through `auto` parameters.
std::string Generator::arrowTemplatePrefix(const ArrowFunction& a) {
    if (a.typeParams.empty()) return std::string();
    std::vector<std::string> names;
    names.reserve(a.typeParams.size());
    for (const auto& tp : a.typeParams) {
        if (!tp) continue;
        names.push_back(mapIdent(tp->name));
    }
    if (names.empty()) return std::string();
    std::string out = "<";
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i != 0) out += ", ";
        out += "typename " + names[i];
    }
    return out + ">";
}

std::string Generator::emitArrow(const ArrowFunction& a,
                                 const std::vector<std::string>& contextParams,
                                 bool byValue) {
    // An async arrow (D40) is a C++20 coroutine: its signature is the
    // runtime's `Promise<T>` and its body yields the value type with
    // `co_return` (arrowBodyText). A program that creates one can schedule
    // continuations, so the loop must be driven before the process exits.
    const bool isAsync = a.isAsync;
    if (isAsync) needsEventLoop_ = true;
    if (intOn()) intFail();

    // The context's expected function type (a binding annotation, a call
    // argument, a field, a return type) fixes the lambda's parameters and
    // return value where the arrow's own resolved types are not concrete.
    std::optional<Type> expectedFn;
    if (expected_ && expected_->kind == TypeKind::Function) expectedFn = *expected_;

    const auto thisUsesBefore = thisUses_;
    ++nestingDepth_;

    // Does the body reference an enclosing-scope Cell binding? A Cell local
    // (`Cell<T> name`, read via `.get()`/written via `.set()`) captured by
    // reference dangles as soon as the enclosing frame returns - an escaping
    // handler (a native `socket.on` callback, a timer) would touch a dead
    // frame. Capturing the Cell by copy copies its handle, which still
    // shares the one binding (spec 10), so it cannot dangle - while every
    // other local keeps the by-reference capture below, preserving live
    // semantics for plain locals mutated through fields/elements.
    //
    // Computed here, BEFORE pushScope() declares this arrow's parameters:
    // `lookup` must resolve against the enclosing scope, and `isCell` reads
    // the enclosing frame's cells (`captures_.frameCells[currentFrameId_]`),
    // which arrowBodyText swaps to this arrow while emitting the body. The
    // arrow's own parameter names are excluded (references to them are the
    // parameters, not captures); names declared inside the body are NOT
    // subtracted - a shadowed name that also names an outer cell adds that
    // cell to the selective capture list, which is harmless (an unused
    // copied Cell handle) where subtracting would risk a genuine dangle.
    //
    // Fail-closed: a body the structural walk could not fully classify
    // (`scan.unmodelled`: an `as`/`!` wrapper, a local class/enum) cannot
    // name its cells for a selective list, so it falls back to whole-list
    // by-value capture below. Globals never count: they are namespace-scope
    // names (`moduleRef`, emit/expr/expr.cpp's emitIdentifier), a
    // module-level binding is never a Cell (detail/class/captures.h), and
    // a by-value capture is not needed for them.
    bool referencesEnclosingCell = false;
    bool unclassifiedBody = false;
    bool capturesVolatileParam = false;
    std::vector<std::string> cellCaptureNames;
    if (!byValue && !isAsync && a.body) {
        ArrowRefScan scan;
        for (const auto& p : a.params) {
            // A parameter default belongs to the enclosing scope (the
            // structural walk's visitFrame treats it the same way), as do
            // the defaults inside a destructuring parameter's pattern,
            // which the body prologue emits inside this lambda.
            if (!p) continue;
            if (p->defaultValue) scan.walk(*p->defaultValue);
            if (p->name) walkPatternDefaults(*p->name, scan);
        }
        scan.walk(*a.body);
        unclassifiedBody = scan.unmodelled;
        if (!unclassifiedBody) {
            std::unordered_set<std::string> paramNames;
            std::vector<std::string> patterns;
            for (const auto& p : a.params) {
                if (!p || !p->name) continue;
                patterns.clear();
                detail::collectPatternNames(*p->name, patterns);
                for (const std::string& n : patterns) paramNames.insert(n);
            }
            for (const std::string& name : scan.names) {
                if (paramNames.count(name) != 0) continue;
                const auto binding = lookup(name);
                if (isCell(name) ||
                    (binding && binding->cell && !binding->global)) {
                    // The capture is spelled as the binding is declared
                    // and read: `mapIdent(name)` (stmt.cpp's declarator,
                    // expr.cpp's emitIdentifier - globals take moduleRef
                    // instead, and never reach here: never cells).
                    cellCaptureNames.push_back(mapIdent(name));
                }
            }
            std::sort(cellCaptureNames.begin(), cellCaptureNames.end());
            cellCaptureNames.erase(
                std::unique(cellCaptureNames.begin(), cellCaptureNames.end()),
                cellCaptureNames.end());
            referencesEnclosingCell = !cellCaptureNames.empty();
            // A Promise-executor resolve/reject parameter captured here
            // dies when the (synchronous) executor returns; capturing it
            // by reference would dangle in any closure stored past that
            // call. Force whole-list by-value capture (copies of the
            // resolver wrappers own the promise state). Name-based: the
            // binding table carries no ids, and the arrow's own parameter
            // names are already excluded above.
            if (!executorParamNameScopes_.empty()) {
                for (const std::string& name : scan.names) {
                    if (paramNames.count(name) != 0) continue;
                    for (const auto& scopeNames :
                         executorParamNameScopes_) {
                        if (scopeNames.count(name) != 0) {
                            capturesVolatileParam = true;
                            break;
                        }
                    }
                    if (capturesVolatileParam) break;
                }
            }
        }
    }

    pushScope();
    const std::vector<std::string> params =
        arrowParamText(a, contextParams, expectedFn);
    // The body text and the lambda's C++ signature (an async arrow's is its
    // Promise type). arrowBodyText also emits the destructuring-parameter
    // prologue and switches the body into the arrow's own return context.
    std::string ret;
    const std::string body = arrowBodyText(a, isAsync, expectedFn, ret);
    popScope();
    --nestingDepth_;

    // `[=] mutable` for a value the enclosing scope may not outlive (a
    // returned closure, a stored field, a call argument, a listener box):
    // copies of a Cell handle still share the binding, and the copy semantics
    // are exactly what spec 10 requires for a non-reassigned local. `mutable`
    // keeps a `count.set(...)` through a by-value cell handle well-formed.
    // An async arrow always captures by value: its coroutine frame outlives
    // the call that started it, so a reference capture could dangle.
    // An arrow whose body references enclosing Cell bindings (the scan
    // above) instead captures exactly those cells by copy -
    // `[&, buf] mutable`: the copied handle stays valid (and shared) after
    // the enclosing frame returns, while plain locals keep by-reference
    // live semantics. Selective form is only for that scan-triggered case:
    // caller-forced byValue and async arrows keep whole-list `[=]`, as does
    // a body the scan could not fully classify (unclassifiedBody).
    // A generic lambda's template parameter list sits between the capture
    // list and the parameter list: `[=]<typename T>(T x) -> T { ... }`.
    const bool captureByValue =
        byValue || isAsync || unclassifiedBody || capturesVolatileParam;
    const bool capturesThis = thisUses_ != thisUsesBefore && lookup("this").has_value();
    std::string out;
    if (captureByValue) {
        out = capturesThis ? "[=, this" : "[=";
        // A main-scope worker owns its thread and cannot be copied. The
        // event loop drains before main destroys these bindings. Borrow only
        // those handles, leaving every other timer capture by value.
        if (currentProgram_ && currentFrameId_ == currentProgram_->nodeId &&
            !topLevelAwait_ && !workerModule_ && a.body && !env_.empty()) {
            ArrowRefScan refs;
            refs.walk(*a.body);
            std::vector<std::string> params;
            for (const auto& param : a.params) {
                if (param && param->name) detail::collectPatternNames(*param->name, params);
            }
            for (const auto& param : params) refs.names.erase(param);
            std::vector<std::string> workers;
            for (const auto& [name, binding] : env_.front()) {
                if (!binding.global && isWorkerHandleType(binding.type) &&
                    refs.names.count(name) != 0) {
                    workers.push_back(mapIdent(name));
                }
            }
            std::sort(workers.begin(), workers.end());
            for (const auto& name : workers) out += ", &" + name;
        }
        out += "]";
    } else if (referencesEnclosingCell) {
        out = "[&";
        if (capturesThis) out += ", this";
        for (const std::string& cellName : cellCaptureNames) out += ", " + cellName;
        out += "]";
    } else {
        out = "[&]";
    }
    out += arrowTemplatePrefix(a);
    out += "(" + joinStrings(params, ", ") + ")";
    // `mutable` strips const from by-copy captures: a copied Cell handle's
    // non-const `set(...)` (and the non-const `get()` a compound write goes
    // through) is ill-formed without it. By-reference captures are
    // unaffected by `mutable`, so it costs nothing there.
    if (captureByValue || referencesEnclosingCell) out += " mutable";
    if (!ret.empty()) out += " -> " + ret;
    out += " {\n" + body + "}";
    return out;
}

}  // namespace cp3
