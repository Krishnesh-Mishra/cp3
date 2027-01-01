// =============================================================================
// src/codegen/src/emit/worker_handles.cpp - the worker handle member surface
// (D80, spec 13).
//
// The main side's `w` and the worker side's `thread` are typed channel handles
// (detail/worker.h). This unit lowers their surface:
//
//     w.postMessage(v)     thread.postMessage(v)   deep copy out/in
//     w.on("message", l)   thread.on("message", l) payload listener
//     w.on("error", l)     thread.on("error", l)   catchable handler errors
//     await w.request(v)                           next Out message
//     w.terminate()                                stop the worker loop
//
// A listener is an inline arrow whose parameter type comes from the channel
// direction (a void direction gets a nullary lambda: the dead parameter is
// declared inside the body so references keep compiling). Sending checks the
// destination direction (CP3906 when void) and the payload (CP3907/CP3908);
// the payload spelling is the same one the worker TU's signature uses. A
// provably-fresh whole-graph temporary in the direct spelling branch moves
// into the channel instead of cloning (`postMessageFresh`/`requestFresh`;
// see `isProvablyFreshPayload` in `workerSendText`).
// =============================================================================
#include "detail/generator/generator.h"
#include "cp3/core/shared_memory_types.hpp"

#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/class/class_model.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"
#include "detail/worker/worker.h"

namespace cp3 {

using namespace detail;

namespace {

// -----------------------------------------------------------------------------
// Move-steal type gate: true when a payload of type `t` must take the cloning
// send even if its expression is provably fresh. A `weak` field is severed by
// `clone` deliberately (value.hpp's Cloner<WeakRef>), so stealing one would
// smuggle a cross-thread weak link into sender-side state; `LocalRef` and
// `CycleRef` handles carry plain (non-atomic) counts - the cycle collector is
// thread-local with no locks (cp3/core/cycle.hpp) - and pooled LocalRef blocks
// must not cross threads either. The walk is cycle-safe (a class may reference
// itself) and fail-closed: anything it cannot prove clean (an unregistered
// class or base, a type parameter, an unknown shape) is excluded. The
// runtime `StealablePayload` trait in worker_channel.hpp is the backstop.
// -----------------------------------------------------------------------------

bool workerPayloadTypeExcluded(const Type& t,
                               std::unordered_set<std::string>& visited);

bool workerClassTypeExcluded(const ClassModel& cm, const Type& t,
                             std::unordered_set<std::string>& visited) {
    if (cm.localRef || cm.cycleCollector) return true;
    for (const ClassMemberModel& m : cm.members) {
        // Methods, constructors, accessors and statics are not stored
        // instance state, so they are not part of the transferred graph.
        if (m.isMethod || m.isStatic || m.method || m.accessor || m.ctor) {
            continue;
        }
        if (m.isWeak) return true;  // clone severs weak links on purpose
        Type fieldType = m.type;
        if (!cm.typeParams.empty() && cm.typeParams.size() == t.parts.size()) {
            fieldType = substituteTypeArgs(m.type, cm.typeParams, t.parts);
        }
        if (workerPayloadTypeExcluded(fieldType, visited)) return true;
    }
    if (!cm.baseName.empty()) {
        const ClassModel* base = ModelRegistry::get().classByName(cm.baseName);
        if (base == nullptr || base->name == cm.name) {
            return true;  // unprovable (or invalid) base graph: clone
        }
        if (workerClassTypeExcluded(
                *base, Type::named(TypeKind::Class, cm.baseName), visited)) {
            return true;
        }
    }
    return false;
}

bool workerPayloadTypeExcluded(const Type& t,
                               std::unordered_set<std::string>& visited) {
    const Type norm = t.isLiteral() ? t.literalBaseType() : t;
    switch (norm.kind) {
        case TypeKind::F64:
        case TypeKind::String:
        case TypeKind::Boolean:
        case TypeKind::Undefined:
        case TypeKind::Null:
        case TypeKind::Void:
        case TypeKind::Enum:
        case TypeKind::Native:
            return false;
        case TypeKind::Array:
        case TypeKind::Union:
        case TypeKind::Nullable: {
            if (norm.parts.empty()) return true;
            for (const Type& part : norm.parts) {
                if (workerPayloadTypeExcluded(part, visited)) return true;
            }
            return false;
        }
        case TypeKind::Object: {
            // Record-shaped graph: guard the walk against self-reference.
            if (!visited.insert(describe(norm)).second) return false;
            std::string structName;
            std::vector<ObjectField> fields;
            if (objectShapeOf(norm, structName, fields)) {
                for (const ObjectField& field : fields) {
                    if (workerPayloadTypeExcluded(field.type, visited)) {
                        return true;
                    }
                }
                return false;
            }
            if (const ObjectModel* om = objectModelOf(norm)) {
                for (const ObjectFieldModel& field : om->fields) {
                    if (workerPayloadTypeExcluded(field.type, visited)) {
                        return true;
                    }
                }
                return om->hasIndex &&
                       workerPayloadTypeExcluded(om->indexType, visited);
            }
            return true;  // unknown shape: clone
        }
        case TypeKind::Class: {
            if (norm.name == "WeakRef" || norm.name == "CycleWeakRef" ||
                norm.name == "LocalRef" || norm.name == "CycleRef") {
                return true;
            }
            const CppInfo ci = classify(norm);
            if (ci.cpp.find("LocalRef<") != std::string::npos ||
                ci.cpp.find("WeakRef<") != std::string::npos ||
                ci.cpp.find("CycleWeakRef<") != std::string::npos ||
                ci.cpp.find("CycleRef<") != std::string::npos) {
                return true;
            }
            if (!visited.insert(describe(norm)).second) return false;
            const ClassModel* cm = classModelOf(norm);
            if (cm == nullptr) return true;  // unregistered class graph: clone
            if (workerClassTypeExcluded(*cm, norm, visited)) return true;
            for (const Type& part : norm.parts) {
                if (workerPayloadTypeExcluded(part, visited)) return true;
            }
            return false;
        }
        default:  // Function, TypeParam, Unknown, Error: unprovable -> clone
            return true;
    }
}

bool workerPayloadTypeExcluded(const Type& t) {
    std::unordered_set<std::string> visited;
    return workerPayloadTypeExcluded(t, visited);
}

}  // namespace

// -----------------------------------------------------------------------------
// The handle member surface: `w.*` / `thread.*`
// -----------------------------------------------------------------------------

void Generator::reportWorkerCode(const Node& node, const std::string& code,
                                 const std::string& message) {
    if (suppressDiagnostics_) return;
    if (node.nodeId != 0 && !reported_.insert(node.nodeId).second) return;
    sink_.error(code, node.span, message);
}

std::string Generator::emitWorkerHandleCall(const CallExpr& c,
                                            const MemberExpr& m) {
    if (!m.object) return std::string();
    const Type recv = effectiveType(*m.object);
    if (recv.name == "$workerRequest") {
        if (c.arguments.size() != 1 || (m.property != "return" && m.property != "reject")) {
            reportWorkerCode(c, "CP3941", "Use request.return(value) or request.reject(error)");
            return "0.0";
        }
        if (!sema_.safeWorkerReplies.count(c.nodeId)) {
            const std::string name = m.object->kind == NodeKind::Identifier
                ? static_cast<const Identifier&>(*m.object).name : "request";
            reportWorkerCode(c, "CP3944", "This retained request may already be settled. "
                "Check if (!" + name + ".settled) immediately before replying. "
                "Recheck after awaiting or calling code that may answer it.");
            return "0.0";
        }
        if (m.property == "return") {
            const auto& arg = *c.arguments.front();
            const auto actual = workerSendArgumentType(arg);
            if (actual && !workerPayloadAccepts(recv.parts[1], *actual, namesp_)) {
                reportWorkerCode(arg, "CP3941", "The value passed to request.return does not match the protocol response type");
                return "0.0";
            }
        }
        const std::string method = m.property == "return" ? "respond" : "reject";
        const auto prior = expected_;
        if (m.property == "return") expected_ = recv.parts[1];
        const auto& arg = *c.arguments.front();
        const auto value = m.property == "return" && arg.kind == NodeKind::ObjectLiteral &&
                           recv.parts[1].kind == TypeKind::Object
            ? objectLiteralForType(static_cast<const ObjectLiteral&>(arg), recv.parts[1])
            : expr(arg);
        expected_ = prior;
        return "(" + expr(*m.object) + ")->" + method + "(" + value + ")";
    }
    if (recv.name == "$poolHandle" || recv.name == "$poolThread") return emitPoolCall(c, m, recv);
    Type in;
    Type out;
    if (!channelHandleParts(recv, in, out)) return std::string();
    const bool workerSide = isThreadHandleType(recv);
    const std::string recvText = expr(*m.object);
    const std::string ownerNS = channelOwnerNS(recv);
    if (!c.typeArgs.empty()) {
        reportWorkerCode(c, diagcode::kWorkerHandleMember,
                         "worker handle calls do not take type arguments");
        return "0.0";
    }
    if (recv.parts.size() == 6) {
        if (workerSide && (m.property == "onRequest" || m.property == "onClose")) {
            if (c.arguments.size() != 1 || c.arguments[0]->kind != NodeKind::ArrowFunction) {
                reportWorkerCode(c, "CP3941", m.property + " requires a single inline callback");
                return "0.0";
            }
            const auto& arrow = static_cast<const ArrowFunction&>(*c.arguments[0]);
            return "(" + recvText + ")." + m.property + "(" +
                workerProtocolListener(arrow, recv, m.property == "onRequest") + ")";
        }
        if (!workerSide && m.property == "close") {
            if (!c.arguments.empty()) reportWorkerCode(c, "CP3941", "close() takes no arguments");
            return "(" + recvText + ").close()";
        }
        if (!workerSide && m.property == "on" && c.arguments.size() == 2 &&
            c.arguments[0]->kind == NodeKind::StringLiteral &&
            static_cast<const StringLiteral&>(*c.arguments[0]).value == "exit" &&
            c.arguments[1]->kind == NodeKind::ArrowFunction) {
            auto& arrow = static_cast<const ArrowFunction&>(*c.arguments[1]);
            return "(" + recvText + ").onExit(" +
                workerListenerText(arrow, Type::f64(), ownerNS, false, false) + ")";
        }
        if (!workerSide && m.property == "request") {
            if (recv.parts[3].isVoid()) {
                reportWorkerCode(c, "CP3941", "Declare request and response in the protocol and register thread.onRequest before requesting a reply");
                return "0.0";
            }
            return workerSendText(c, recvText, WorkerChannel{recv.parts[3], recv.parts[4]},
                                  ownerNS, WorkerSendSurface::MainRequest);
        }
    }
    if (m.property == "on") {
        return workerOnText(c, recvText, workerSide ? in : out, ownerNS,
                            workerSide);
    }
    if (m.property == "postMessage") {
        const WorkerSendSurface surface =
            workerSide ? WorkerSendSurface::WorkerPost
                       : WorkerSendSurface::MainPost;
        return workerSendText(c, recvText, WorkerChannel{in, out}, ownerNS,
                              surface);
    }
    if (m.property == "request" && !workerSide) {
        return workerSendText(c, recvText, WorkerChannel{in, out}, ownerNS,
                              WorkerSendSurface::MainRequest);
    }
    if (m.property == "terminate" && !workerSide) {
        return workerTerminateText(c, recvText);
    }
    reportWorkerCode(c, diagcode::kWorkerHandleMember,
                     "this member is not part of the worker handle surface "
                     "(main: postMessage / on / request / terminate; worker: "
                     "on / postMessage)");
    return "0.0";
}

std::string Generator::workerOnText(const CallExpr& c, const std::string& recv,
                                    const Type& direction,
                                    const std::string& ownerNS,
                                    bool workerSide) {
    if (c.arguments.size() != 2 || !c.arguments[0] || !c.arguments[1] ||
        c.arguments[0]->kind != NodeKind::StringLiteral ||
        c.arguments[1]->kind != NodeKind::ArrowFunction) {
        reportWorkerCode(c, diagcode::kWorkerHandleMember,
                         "on(event, listener) takes a literal \"message\" or "
                         "\"error\" and an inline arrow listener");
        return "0.0";
    }
    const std::string event = static_cast<const StringLiteral&>(*c.arguments[0]).value;
    if (event != "message" && event != "error") {
        reportWorkerCode(c, diagcode::kWorkerHandleMember,
                         "the worker event must be \"message\" or \"error\"");
        return "0.0";
    }
    const auto& arrow = static_cast<const ArrowFunction&>(*c.arguments[1]);
    const std::string listener =
        workerListenerText(arrow, direction, ownerNS, event == "error", workerSide);
    return "(" + recv + ")." + (event == "error" ? "onError" : "onMessage") +
           "(" + listener + ")";
}

std::string Generator::workerSendText(const CallExpr& c, const std::string& recv,
                                      const WorkerChannel& channel,
                                      const std::string& ownerNS,
                                      WorkerSendSurface surface) {
    const bool workerSide = surface == WorkerSendSurface::WorkerPost;
    const Type& direction = workerSide ? channel.out : channel.in;
    const Type& opposite = workerSide ? channel.in : channel.out;
    const std::string method =
        surface == WorkerSendSurface::MainRequest ? "request" : "postMessage";
    // `request` needs a reply: a `Worker<In, undefined>` has no Out channel to
    // carry one, so the member is a compile error even though the In direction
    // is a valid payload.
    if (surface == WorkerSendSurface::MainRequest && opposite.isVoid()) {
        reportWorkerCode(c, diagcode::kWorkerVoidSend,
                         "this worker's Out direction is empty: the main side "
                         "cannot request a reply");
        return "0.0";
    }
    if (c.arguments.size() != 1 || !c.arguments.front() ||
        c.arguments.front()->kind == NodeKind::SpreadElement) {
        reportWorkerCode(c, diagcode::kWorkerHandleMember,
                         method + "(...) takes exactly one message value");
        return "0.0";
    }
    if (direction.isVoid()) {
        reportWorkerCode(c, diagcode::kWorkerVoidSend,
                         workerSide
                             ? "this worker's Out direction is empty: the worker "
                               "cannot send messages"
                             : "this worker's In direction is empty: the main "
                               "side cannot send messages");
        return "0.0";
    }
    const Expr& arg = *c.arguments.front();
    const std::optional<Type> actualType = workerSendArgumentType(arg);
    const std::string actual =
        actualType ? workerPayloadText(*actualType, namesp_) : std::string();
    if (!actualType || actual.empty()) {
        reportWorkerCode(arg, diagcode::kWorkerPayloadNotCopyable,
                         "worker messages are deep-copied: payloads must be "
                         "copyable value types (numbers, strings, booleans, "
                         "arrays, records, enums, or unions/options of those)");
        return "0.0";
    }
    const std::string expected = workerPayloadText(direction, ownerNS);
    if (!expected.empty() &&
        !workerPayloadAccepts(direction, *actualType, ownerNS)) {
        reportWorkerCode(arg, diagcode::kWorkerPayloadMismatch,
                         "this message's type does not match the channel's " +
                             std::string(workerSide ? "Out" : "In") +
                             " type (the Thread<In, Out> annotation)");
        return "0.0";
    }
    // Move-steal freshness, applied ONLY in the direct branch below (the
    // spelling of the actual payload is the channel's own, and `expr(arg)`
    // is evaluated exactly once into `text`): the argument is a whole-graph
    // temporary - every value it reads is created by the expression itself -
    // so the send may move it into the queue slot instead of deep-copying.
    // The sender holds only references into that fresh graph, and the move
    // nulls the temporary's handles, so its destruction frees nothing that
    // was transferred. Anything that reads pre-existing state stays on the
    // cloning path: an identifier, a member/index read, a call result, a
    // spread, a shorthand or computed property, a conditional, a template
    // interpolation. The conversion branches are excluded in v1: they
    // rebuild fields from (or wrap) the source value rather than emitting
    // the fresh temporary itself. The type gate above additionally rejects
    // payloads carrying weak links or thread-confined handles.
    const std::function<bool(const Expr&)> isProvablyFreshPayload =
        [&](const Expr& e) -> bool {
            switch (e.kind) {
                case NodeKind::NumberLiteral:
                case NodeKind::StringLiteral:
                case NodeKind::BoolLiteral:
                case NodeKind::NullLiteral:
                case NodeKind::UndefinedLiteral:
                    return true;
                case NodeKind::ObjectLiteral: {
                    const auto& lit = static_cast<const ObjectLiteral&>(e);
                    for (const auto& prop : lit.properties) {
                        // No spread (its value is a SpreadElement, recursion
                        // below rejects it too; a null key rejects it here),
                        // no computed keys, no methods, and no shorthand:
                        // `{ a }` reads the variable `a`, by definition not
                        // fresh even though its value node is an Identifier
                        // copy the recursion would reject anyway.
                        if (!prop || prop->computed || prop->shorthand ||
                            prop->isMethod || !prop->key || !prop->value) {
                            return false;
                        }
                        if (!isProvablyFreshPayload(*prop->value)) return false;
                    }
                    return true;
                }
                case NodeKind::ArrayLiteral: {
                    const auto& lit = static_cast<const ArrayLiteral&>(e);
                    for (const auto& element : lit.elements) {
                        if (!element ||
                            element->kind == NodeKind::SpreadElement ||
                            !isProvablyFreshPayload(*element)) {
                            return false;
                        }
                    }
                    return true;
                }
                case NodeKind::NewExpr: {
                    const auto& ne = static_cast<const NewExpr&>(e);
                    if (!ne.callee ||
                        (ne.callee->kind != NodeKind::Identifier &&
                         ne.callee->kind != NodeKind::MemberExpr)) {
                        return false;
                    }
                    // `new Worker(...)` builds a channel handle, not a
                    // payload - by its result type, and by name where sema
                    // has not resolved it.
                    if (isChannelHandleType(effectiveType(e))) return false;
                    if (ne.callee->kind == NodeKind::Identifier &&
                        static_cast<const Identifier&>(*ne.callee).name ==
                            "Worker") {
                        return false;
                    }
                    for (const auto& arg : ne.arguments) {
                        if (!arg || !isProvablyFreshPayload(*arg)) return false;
                    }
                    // Fresh arguments are not enough: a constructor that
                    // stashes `this` (or an argument) into a global/static
                    // gives the sender a live alias to the graph that
                    // sendFresh moves across the thread boundary, defeating
                    // clone isolation. Require a constructor that cannot
                    // escape: every statement is `this.field = <pure value>`
                    // (no calls, no `this` reads in values), and every
                    // field initializer is equally pure. Anything else
                    // (unknown arity, super calls, other statements)
                    // keeps the cloning path.
                    const Type resultType = effectiveType(e);
                    const detail::ClassModel* model =
                        detail::classModelOf(resultType);
                    if (model == nullptr) return false;
                    // Identifiers are pure only when they resolve to a
                    // parameter of the constructor currently being scanned
                    // (`pureParams`, swapped per constructor): a global or
                    // captured read could alias sender state into the graph
                    // or run a getter. Member/index reads are rejected
                    // outright for the same reason.
                    std::unordered_set<std::uint32_t> pureParams;
                    const std::function<bool(const Expr&)> pureValue =
                        [&](const Expr& v) -> bool {
                        switch (v.kind) {
                            case NodeKind::NumberLiteral:
                            case NodeKind::StringLiteral:
                            case NodeKind::BoolLiteral:
                            case NodeKind::NullLiteral:
                            case NodeKind::UndefinedLiteral:
                                return true;
                            case NodeKind::Identifier: {
                                const auto binding =
                                    sema_.resolvedBindings.find(v.nodeId);
                                return binding != sema_.resolvedBindings.end() &&
                                       pureParams.count(binding->second) != 0;
                            }
                            case NodeKind::ObjectLiteral: {
                                const auto& lit =
                                    static_cast<const ObjectLiteral&>(v);
                                for (const auto& prop : lit.properties) {
                                    if (!prop || !prop->value ||
                                        prop->shorthand || prop->computed ||
                                        !pureValue(*prop->value)) {
                                        return false;
                                    }
                                }
                                return true;
                            }
                            case NodeKind::ArrayLiteral: {
                                const auto& lit =
                                    static_cast<const ArrayLiteral&>(v);
                                for (const auto& el : lit.elements) {
                                    if (!el || el->kind == NodeKind::SpreadElement ||
                                        !pureValue(*el)) {
                                        return false;
                                    }
                                }
                                return true;
                            }
                            case NodeKind::MemberExpr:
                            case NodeKind::IndexExpr:
                                // Reads through objects can run getters or
                                // alias sender state; clone path keeps them.
                                return false;
                            case NodeKind::BinaryExpr: {
                                const auto& b =
                                    static_cast<const BinaryExpr&>(v);
                                return b.left && b.right &&
                                       pureValue(*b.left) && pureValue(*b.right);
                            }
                            case NodeKind::UnaryExpr: {
                                const auto& u =
                                    static_cast<const UnaryExpr&>(v);
                                return u.operand && pureValue(*u.operand);
                            }
                            case NodeKind::ConditionalExpr: {
                                const auto& c =
                                    static_cast<const ConditionalExpr&>(v);
                                return c.condition && c.whenTrue &&
                                       c.whenFalse &&
                                       pureValue(*c.condition) &&
                                       pureValue(*c.whenTrue) &&
                                       pureValue(*c.whenFalse);
                            }
                            default:
                                return false;
                        }
                    };
                    // Walk the constructor chain: derived ctor (arity must
                    // match the `new` arguments; implicit default only when
                    // there are none) and every base ctor reachable via
                    // `baseName`. Field initializers run with no parameters
                    // in scope (identifiers there reject). A super(...) call
                    // statement fails the this.field-only scan below, which
                    // is the conservative outcome for explicit base calls.
                    {
                        std::unordered_set<const detail::ClassModel*> visited;
                        const detail::ClassModel* cur = model;
                        bool derived = true;
                        while (cur != nullptr) {
                            if (!visited.insert(cur).second) return false;
                            pureParams.clear();
                            for (const auto& member : cur->members) {
                                if (!member.field || !member.field->initializer) {
                                    continue;
                                }
                                if (!pureValue(*member.field->initializer)) {
                                    return false;
                                }
                            }
                            const ConstructorDeclaration* ctor = nullptr;
                            int ctorCount = 0;
                            for (const auto& member : cur->members) {
                                const ConstructorDeclaration* candidate =
                                    member.ctor;
                                if (candidate == nullptr) continue;
                                ++ctorCount;
                                // Derived: the invoked ctor matches the
                                // `new` arity exactly. Base: an implicit
                                // super() passes no arguments, so only a
                                // zero-parameter ctor is provably invoked.
                                // Two candidates at the invoked arity make
                                // the invoked ctor ambiguous -> clone path.
                                const std::size_t invokedArity =
                                    derived ? ne.arguments.size() : 0;
                                if (candidate->params.size() == invokedArity) {
                                    if (ctor != nullptr) return false;
                                    ctor = candidate;
                                }
                            }
                            if (ctorCount > 1) return false;
                            if (ctor == nullptr && ctorCount > 0) {
                                // A declared ctor exists but the invoked
                                // arity matches none (a zero-arg `new`
                                // against an all-defaults ctor, or an
                                // implicit super() against a defaulted
                                // base ctor): its defaults/body would run
                                // unscanned. Clone path.
                                return false;
                            }
                            if (derived && ctor == nullptr &&
                                ctorCount == 0 &&
                                !ne.arguments.empty()) {
                                return false;
                            }
                            if (ctor != nullptr) {
                                for (const auto& param : ctor->params) {
                                    if (!param) continue;
                                    // A default runs at construction: it
                                    // must be pure under the parameters
                                    // declared before it (later params are
                                    // not yet bound when it evaluates, and
                                    // globals alias sender state).
                                    if (param->defaultValue &&
                                        !pureValue(*param->defaultValue)) {
                                        return false;
                                    }
                                    pureParams.insert(param->nodeId);
                                    if (param->name &&
                                        param->name->kind ==
                                            NodeKind::Identifier) {
                                        const auto binding =
                                            sema_.resolvedBindings.find(
                                                param->name->nodeId);
                                        if (binding !=
                                            sema_.resolvedBindings.end()) {
                                            pureParams.insert(binding->second);
                                        }
                                    }
                                }
                                if (!ctor->body ||
                                    ctor->body->kind !=
                                        NodeKind::BlockStatement) {
                                    return false;
                                }
                                for (const auto& stmtPtr :
                                     static_cast<const BlockStatement&>(
                                         *ctor->body)
                                         .body) {
                                    if (!stmtPtr ||
                                        stmtPtr->kind !=
                                            NodeKind::expressionstatement) {
                                        return false;
                                    }
                                    const auto& exprStmt =
                                        static_cast<const expressionstatement&>(
                                            *stmtPtr);
                                    if (!exprStmt.expression ||
                                        exprStmt.expression->kind !=
                                            NodeKind::AssignmentExpr) {
                                        return false;
                                    }
                                    const auto& assign =
                                        static_cast<const AssignmentExpr&>(
                                            *exprStmt.expression);
                                    if (assign.op != AssignOp::Assign ||
                                        !assign.target || !assign.value ||
                                        assign.target->kind !=
                                            NodeKind::MemberExpr) {
                                        return false;
                                    }
                                    const auto& target =
                                        static_cast<const MemberExpr&>(
                                            *assign.target);
                                    if (target.optional || !target.object ||
                                        target.object->kind !=
                                            NodeKind::ThisExpr) {
                                        return false;
                                    }
                                    // `this.field = v` through an accessor
                                    // setter runs user code that can stash
                                    // `this` globally; only plain data
                                    // fields keep the steal.
                                    if (findClassAccessor(*cur, target.property,
                                                          false) != nullptr) {
                                        return false;
                                    }
                                    if (!pureValue(*assign.value)) {
                                        return false;
                                    }
                                }
                            }
                            derived = false;
                            if (cur->baseName.empty()) break;
                            cur = detail::ModelRegistry::get().classByName(
                                cur->baseName);
                            if (cur == nullptr) return false;
                        }
                    }
                    return true;
                }
                default:
                    return false;
            }
        };
    std::string text;
    Type expectedObject;
    Type actualObject;
    bool expectedOptional = false;
    bool actualOptional = false;
    bool steal = false;
    if (expected == workerPayloadText(*actualType, namesp_)) {
        text = expr(arg);
        steal = isProvablyFreshPayload(arg) &&
                !workerPayloadTypeExcluded(*actualType);
    } else if (objectReceiver(direction, expectedObject, expectedOptional) &&
               objectReceiver(*actualType, actualObject, actualOptional) &&
               expectedOptional == actualOptional) {
        // A record literal (or a variable of a narrower shape) becomes the
        // expected struct; fields that are unions/options are converted in
        // workerObjectConversion.
        text = workerObjectConversion(direction, *actualType, expr(arg), ownerNS);
        if (text.empty()) text = expr(arg);
    } else {
        text = workerPayloadConversion(direction, expected, *actualType, expr(arg));
    }
    return "(" + recv + ")." + method + (steal ? "Fresh" : "") + "(" + text + ")";
}

std::string Generator::workerTerminateText(const CallExpr& c,
                                           const std::string& recv) {
    if (!c.arguments.empty()) {
        reportWorkerCode(c, diagcode::kWorkerHandleMember,
                         "terminate() takes no arguments");
        return "0.0";
    }
    return "(" + recv + ").terminate()";
}

// -----------------------------------------------------------------------------
// Payloads: the C++ spelling of one channel direction, when it is copyable
// -----------------------------------------------------------------------------

std::string Generator::workerPayloadText(const Type& raw,
                                         const std::string& ownerNS) const {
    Type t = raw;
    if (t.isLiteral()) t = t.literalBaseType();
    // Sema reports imported enums as Class-nominal types (the importing
    // unit has no declaration to pin the kind), while this unit re-emits
    // them as C++ enums. Respell them here so the payload's C++ spelling
    // names the re-emitted enum (same rule the channel construction uses).
    rewriteEnumTypes(t);
    if (t.isVoid()) return "void";
    if (isSharedMemoryType(t)) return classify(t).cpp;
    if (t.kind == TypeKind::Class && t.name == "$messaging:Port") {
        return classify(t).cpp;
    }
    if (t.kind == TypeKind::Enum) {
        if (t.name.empty()) return std::string();
        const std::string& ns = ownerNS.empty() ? namesp_ : ownerNS;
        return "::" + ns + "::" + mapIdent(t.name);
    }
    if (t.name == "$workerRequest" || isChannelHandleType(t) || isPromiseType(t) || isEventEmitterType(t)) {
        return std::string();
    }
    if (t.kind == TypeKind::Function) return std::string();
    // A structural record is a payload only when every field is one too: a
    // record carrying a function (or another non-copyable value) is not.
    if (t.kind == TypeKind::Object) {
        std::string structName;
        std::vector<ObjectField> fields;
        if (!objectShapeOf(t, structName, fields)) return std::string();
        for (const ObjectField& field : fields) {
            if (workerPayloadText(field.type, ownerNS).empty()) {
                return std::string();
            }
        }
    }
    // Arrays, unions and options recurse: a non-copyable element/part makes
    // the whole value non-copyable.
    if (t.kind == TypeKind::Array) {
        if (!t.parts.empty() && workerPayloadText(t.parts.front(), ownerNS).empty()) {
            return std::string();
        }
    }
    if (t.kind == TypeKind::Union || t.kind == TypeKind::Nullable) {
        for (const Type& part : t.parts) {
            if (part.isNullish()) continue;
            if (workerPayloadText(part, ownerNS).empty()) return std::string();
        }
    }
    const CppInfo ci = classify(t);
    if (!ci.representable) return std::string();
    switch (ci.shape) {
        case Shape::Number:
        case Shape::Native:
        case Shape::String:
        case Shape::Bool:
        case Shape::Array:
        case Shape::Object:
        case Shape::Union:
        case Shape::Optional:
        case Shape::Maybe:
            return ci.cpp;
        default:
            return std::string();
    }
}

std::optional<Type> Generator::workerSendArgumentType(const Expr& arg) const {
    const Type direct = effectiveType(arg);
    if (!workerPayloadText(direct, namesp_).empty()) return direct;
    // A member read over a record shape: sema types reads through the worker
    // channel's unannotated parameters as ambient, so the shape the channel
    // fixes is what names the field. Its cp3 type is the payload type.
    if (arg.kind != NodeKind::MemberExpr) return std::nullopt;
    const auto& m = static_cast<const MemberExpr&>(arg);
    if (!m.object || m.property.empty()) return std::nullopt;
    Type object;
    bool optional = false;
    if (!objectReceiver(effectiveType(*m.object), object, optional)) {
        return std::nullopt;
    }
    std::string structName;
    std::vector<ObjectField> fields;
    if (!objectShapeOf(object, structName, fields)) return std::nullopt;
    for (const ObjectField& field : fields) {
        if (field.name == m.property) return field.type;
    }
    return std::nullopt;
}

bool Generator::workerPayloadAccepts(const Type& expected, const Type& actual,
                                     const std::string& ownerNS) const {
    const Type actualNorm = actual.isLiteral() ? actual.literalBaseType() : actual;
    const std::string expectedCpp = workerPayloadText(expected, ownerNS);
    const std::string actualCpp = workerPayloadText(actual, namesp_);
    if (expectedCpp.empty() || actualCpp.empty()) return false;
    if (expectedCpp == actualCpp) return true;
    // An enum is a structural payload: the entry and a worker unit each declare
    // their own `enum class` (they are separate TUs), but the message carries
    // member values. Same-named enums therefore match, as do the enum members
    // of a union/option.
    if (expected.kind == TypeKind::Enum && actualNorm.kind == TypeKind::Enum &&
        expected.name == actualNorm.name) {
        return true;
    }
    // A member value is a valid payload for a union/option: the C++
    // variant/optional constructor selects the case (the conversion helper
    // spells that construction when the C++ types differ).
    if (expected.isUnion() || expected.isNullable()) {
        for (const Type& part : expected.parts) {
            if (part.isNullish()) continue;
            if (part == actualNorm) return true;
        }
    }
    // Records are structural too: a literal with a narrower field type (`{ v: 1
    // }` against `{ v: number | string }`) conforms when every expected field
    // accepts the corresponding actual field. `workerObjectConversion` spells
    // the struct-to-struct construction at the send site.
    Type expectedObject;
    Type actualObject;
    bool expectedOptional = false;
    bool actualOptional = false;
    if (objectReceiver(expected, expectedObject, expectedOptional) &&
        objectReceiver(actualNorm, actualObject, actualOptional) &&
        expectedOptional == actualOptional) {
        std::string expectedName;
        std::string actualName;
        std::vector<ObjectField> expectedFields;
        std::vector<ObjectField> actualFields;
        if (!objectShapeOf(expectedObject, expectedName, expectedFields) ||
            !objectShapeOf(actualObject, actualName, actualFields)) {
            return false;
        }
        for (const ObjectField& expectedField : expectedFields) {
            const ObjectField* actualField = nullptr;
            for (const ObjectField& field : actualFields) {
                if (field.name == expectedField.name) actualField = &field;
            }
            if (actualField == nullptr ||
                !workerPayloadAccepts(expectedField.type, actualField->type,
                                      ownerNS)) {
                return false;
            }
        }
        return true;
    }
    return false;
}

std::string Generator::workerPayloadConversion(const Type& expected,
                                               const std::string& expectedCpp,
                                               const Type& actual,
                                               const std::string& text) const {
    const std::string actualCpp = workerPayloadText(actual, namesp_);
    if (actualCpp.empty() || actualCpp == expectedCpp) return text;
    if (expected.kind == TypeKind::Enum && actual.kind == TypeKind::Enum &&
        expected.name == actual.name) {
        return "static_cast<" + expectedCpp + ">(" + text + ")";
    }
    if ((expected.isUnion() || expected.isNullable()) && !expectedCpp.empty()) {
        return expectedCpp + "(" + text + ")";
    }
    return text;
}

std::string Generator::workerObjectConversion(const Type& expected,
                                              const Type& actual,
                                              const std::string& text,
                                              const std::string& ownerNS) const {
    Type expectedObject;
    Type actualObject;
    bool expectedOptional = false;
    bool actualOptional = false;
    if (!objectReceiver(expected, expectedObject, expectedOptional) ||
        !objectReceiver(actual, actualObject, actualOptional) ||
        expectedOptional != actualOptional) {
        return std::string();
    }
    std::string expectedName;
    std::string actualName;
    std::vector<ObjectField> expectedFields;
    std::vector<ObjectField> actualFields;
    if (!objectShapeOf(expectedObject, expectedName, expectedFields) ||
        !objectShapeOf(actualObject, actualName, actualFields)) {
        return std::string();
    }
    // Plain objects are reference handles (`Ref<Struct>`): the fields are read
    // through the pointee, and an optional source is opened once so the
    // conversion keeps the empty case.
    const std::string source = expectedOptional ? "(*cp3_o)" : text;
    std::vector<std::string> values;
    for (const ObjectField& expectedField : expectedFields) {
        const ObjectField* actualField = nullptr;
        for (const ObjectField& field : actualFields) {
            if (field.name == expectedField.name) actualField = &field;
        }
        if (actualField == nullptr) return std::string();
        const std::string fieldText =
            source + "->" + mapIdent(actualField->name);
        if (!workerPayloadAccepts(expectedField.type, actualField->type,
                                  ownerNS)) {
            return std::string();
        }
        if (workerPayloadText(expectedField.type, ownerNS) ==
            workerPayloadText(actualField->type, namesp_)) {
            values.push_back(fieldText);
            continue;
        }
        if (expectedField.type.kind == TypeKind::Object &&
            actualField->type.kind == TypeKind::Object) {
            const std::string nested = workerObjectConversion(
                expectedField.type, actualField->type, fieldText, ownerNS);
            if (nested.empty()) return std::string();
            values.push_back(nested);
            continue;
        }
        values.push_back(workerPayloadConversion(
            expectedField.type, expectedField.cpp, actualField->type,
            fieldText));
    }
    std::string out = "::cp3::runtime::makeRef<" + expectedName + ">(" +
                      expectedName + "{";
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i != 0) out += ", ";
        out += values[i];
    }
    out += "})";
    if (!expectedOptional) return out;
    return "([&]{ auto cp3_o = (" + text +
           "); return cp3_o.has_value() ? std::optional<::cp3::runtime::Ref<" +
           expectedName + ">>(" + out + ") : std::nullopt; }())";
}

}  // namespace cp3
