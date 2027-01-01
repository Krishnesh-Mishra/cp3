// The flow pass runs after type checking, so declaration IDs distinguish
// shadowed names and function-effect summaries are available. A job is keyed
// by its call site, not by the variable that happens to hold its promise.
#include "detail/parallel_flow.h"
#include "detail/request_flow.h"
#include "detail/parallel_children.h"
#include "detail/parallel_check.h"

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>

namespace cp3::parallel_detail {
namespace {

using Id = std::uint32_t;
using Ids = std::set<Id>;
using Uses = std::map<Id, bool>; // true means exclusive

bool kind(Node* n, NodeKind k) { return n && n->kind == k; }

std::string nameOf(Node* n) {
    return kind(n, NodeKind::Identifier) ? static_cast<Identifier*>(n)->name : "";
}

MemberExpr* member(CallExpr& call) {
    if (!kind(call.callee.get(), NodeKind::MemberExpr)) return nullptr;
    return static_cast<MemberExpr*>(call.callee.get());
}

bool isFunction(Node* n) {
    return kind(n, NodeKind::FunctionDeclaration) || kind(n, NodeKind::ArrowFunction) ||
           kind(n, NodeKind::MethodDeclaration) || kind(n, NodeKind::ConstructorDeclaration) ||
           kind(n, NodeKind::AccessorDeclaration);
}

bool isJob(const std::string& method) {
    return method == "for" || method == "run" || method == "map" || method == "reduce";
}

Expr* unwrap(Expr* e) {
    while (e) {
        if (kind(e, NodeKind::AsExpr)) e = static_cast<AsExpr*>(e)->expression.get();
        else if (kind(e, NodeKind::NonNullExpr)) e = static_cast<NonNullExpr*>(e)->expression.get();
        else break;
    }
    return e;
}

Identifier* base(Expr* e) {
    while ((e = unwrap(e))) {
        if (kind(e, NodeKind::Identifier)) return static_cast<Identifier*>(e);
        if (kind(e, NodeKind::MemberExpr)) e = static_cast<MemberExpr*>(e)->object.get();
        else if (kind(e, NodeKind::IndexExpr)) e = static_cast<IndexExpr*>(e)->object.get();
        else return nullptr;
    }
    return nullptr;
}

Expr* target(Node* n) {
    if (kind(n, NodeKind::AssignmentExpr)) return static_cast<AssignmentExpr*>(n)->target.get();
    if (kind(n, NodeKind::UpdateExpr)) return static_cast<UpdateExpr*>(n)->operand.get();
    if (kind(n, NodeKind::CallExpr)) {
        auto* m = member(*static_cast<CallExpr*>(n));
        if (m && isMutatingMethod(m->property)) return m->object.get();
    }
    return nullptr;
}

struct Job {
    Node* source = nullptr;
    Id owner = 0; // nonzero only for Worker requests and WorkerPool jobs
    std::string label;
    Uses captures;
};

// A successful Promise.all joins every input. Its rejection, like a race,
// may occur while other inputs are still running. Keep both facts even when
// the promise is named first and awaited much later.
struct Join {
    Ids success;
    Ids failure;
    bool list = false;
    bool infallible = false;
};

struct State {
    bool reachable = true;
    Ids pending; // live on at least one path
    Ids idle; // known available on every path
    std::map<Id, Join> joins;
    static State dead() {
        State state;
        state.reachable = false;
        return state;
    }
};

Ids common(const Ids& a, const Ids& b) {
    Ids both;
    for (Id key : a) if (b.count(key)) both.insert(key);
    return both;
}

State merge(State a, const State& b) {
    if (!a.reachable) return b;
    if (!b.reachable) return a;
    a.pending.insert(b.pending.begin(), b.pending.end());
    a.idle = common(a.idle, b.idle);
    for (auto it = a.joins.begin(); it != a.joins.end();) {
        const auto other = b.joins.find(it->first);
        auto& fact = it->second;
        if (other == b.joins.end() || other->second.list != fact.list) {
            it = a.joins.erase(it);
        } else {
            fact.success = common(fact.success, other->second.success);
            fact.failure = common(fact.failure, other->second.failure);
            fact.infallible &= other->second.infallible;
            ++it;
        }
    }
    return a;
}

struct Flow {
    Flow(SemaResult& out, const FlowReport& report) : sema(out), emit(report) {}

    SemaResult& sema;
    const FlowReport& emit;
    std::unordered_map<Id, Id> aliases, owners;
    std::unordered_map<Id, Node*> parents;
    std::map<Id, Node*> nodes;
    std::map<Id, Job> jobs;
    std::map<Id, Ids> borrowers;
    // Only an actual array capture has a runtime reservation. For example,
    // checking the array extracted from a borrowed record cannot establish
    // that the worker has finished reading the record.
    Ids indirectStorage;
    std::unordered_map<Id, std::string> handles;
    std::map<Id, Ids> invalidates;
    Ids dynamicFunctions;
    std::set<std::string> imports;
    std::set<std::pair<Id, std::string>> reported;
    std::map<Id, Id> arrowBindings;
    Id scope = 0;
    bool canCatch = false;
    State* exceptional = nullptr;
    State* breaks = nullptr;
    State* continues = nullptr;
    State* returns = nullptr;

    Id binding(Node* node) const {
        if (!node) return 0;
        auto it = sema.resolvedBindings.find(node->nodeId);
        return it == sema.resolvedBindings.end() ? 0 : it->second;
    }

    Id storage(Id declaration) {
        if (!declaration) return 0;
        auto it = aliases.find(declaration);
        if (it == aliases.end()) return declaration;
        return it->second = storage(it->second);
    }

    Id root(Expr* e) { return storage(binding(base(e))); }

    void link(Id a, Id b) {
        a = storage(a);
        b = storage(b);
        if (a && b && a != b) aliases[std::max(a,b)] = std::min(a,b);
    }

    bool array(Node* n) const {
        const auto* type = n ? sema.typeOf(n->nodeId) : nullptr;
        return type && type->kind == TypeKind::Array;
    }

    bool reference(Node* n) const {
        const auto* t = n ? sema.typeOf(n->nodeId) : nullptr;
        return t && (t->kind == TypeKind::Array || t->kind == TypeKind::Object ||
                     t->kind == TypeKind::Class || t->kind == TypeKind::Nullable ||
                     t->kind == TypeKind::Union);
    }

    void problem(Node* n, const char* code, const std::string& message,
                 const std::string& hint, std::optional<DiagnosticEdit> edit = {}) {
        if (n && reported.emplace(n->nodeId, code).second)
            emit(code, n->span, message + ". " + hint, hint, std::move(edit));
    }

    void index(Node* n, Node* parent, Id fn) {
        if (!n) return;
        nodes[n->nodeId] = n;
        owners[n->nodeId] = fn;
        parents[n->nodeId] = parent;
        if (auto* type = sema.typeOf(n->nodeId); type && kind(n, NodeKind::Identifier)) {
            const Id id = binding(n);
            if (id && (type->name == "$poolHandle" || type->name == "WorkerPool"))
                handles[id] = "WorkerPool";
            if (id && (type->name == "$workerHandle" || type->name == "Worker"))
                handles[id] = "Worker";
        }
        if (kind(n, NodeKind::ImportDeclaration)) {
            auto& d = static_cast<ImportDeclaration&>(*n);
            if (d.source == "std/concurrency") {
                for (auto& spec : d.specifiers) {
                    if (spec && spec->local == spec->imported) imports.insert(spec->local);
                }
            }
        }
        if (kind(n, NodeKind::VariableDeclarator)) {
            auto& v = static_cast<VariableDeclarator&>(*n);
            if (kind(v.init.get(), NodeKind::ArrowFunction))
                arrowBindings[v.nodeId] = v.init->nodeId;
            if (kind(v.init.get(), NodeKind::NewExpr)) {
                auto& ctor = static_cast<NewExpr&>(*v.init);
                const std::string name = nameOf(ctor.callee.get());
                if (name == "Worker" || name == "WorkerPool") handles[v.nodeId] = name;
            }
        }
        if (isFunction(n)) fn = n->nodeId;
        children(*n, [&](Node* child) { index(child, n, fn); });
    }

    // May-alias groups are deliberately conservative. Aggregate fields share
    // a root with their owner. Copies of numbers are independent values.
    void aliasValue(Id id, Expr* value) {
        value = unwrap(value);
        if (!value || !id) return;
        if (reference(value)) link(id, root(value));
        if (kind(value, NodeKind::ObjectLiteral)) {
            for (auto& p : static_cast<ObjectLiteral&>(*value).properties)
                if (p) aliasValue(id, p->value.get());
        } else if (kind(value, NodeKind::ArrayLiteral)) {
            for (auto& item : static_cast<ArrayLiteral&>(*value).elements) aliasValue(id, item.get());
        } else if (kind(value, NodeKind::ConditionalExpr)) {
            auto& c = static_cast<ConditionalExpr&>(*value);
            aliasValue(id, c.whenTrue.get());
            aliasValue(id, c.whenFalse.get());
        } else if (kind(value, NodeKind::LogicalExpr)) {
            auto& c = static_cast<LogicalExpr&>(*value);
            aliasValue(id, c.left.get());
            aliasValue(id, c.right.get());
        } else if (kind(value, NodeKind::CallExpr) && reference(value)) {
            auto& c = static_cast<CallExpr&>(*value);
            const auto* effects = sema.effectsOf(callee(c));
            if (nameOf(c.callee.get()) == "structuredClone") return;
            for (std::size_t i = 0; i < c.arguments.size(); ++i) {
                if (!effects || i >= effects->paramEffects.size() ||
                    (effects->paramEffects[i] & ParamEffect::kMayReturn))
                    aliasValue(id, c.arguments[i].get());
            }
            if (auto* m = member(c); m && !isParallelRoot(m->object.get()))
                link(id, root(m->object.get()));
        }
    }

    // Tie ordinary reference parameters of local parallel helpers back to
    // each caller. Otherwise f(a,a) could defeat an independent-input proof
    // in f(out,input), or a callback could write the caller's copy while f
    // is suspended. Only helpers which can actually start a job need this.
    void aliasParameters() {
        Ids helpers;
        std::vector<CallExpr*> calls;
        for (const auto& [id, n] : nodes) {
            if (!kind(n, NodeKind::CallExpr)) continue;
            auto& call = static_cast<CallExpr&>(*n);
            if (auto* m = member(call); m && isParallelRoot(m->object.get()) && isJob(m->property))
                helpers.insert(owners[id]);
            if (callee(call)) calls.push_back(&call);
        }
        bool changed;
        do {
            changed = false;
            for (auto* c : calls) {
                if (helpers.count(callee(*c))) changed |= helpers.insert(owners[c->nodeId]).second;
            }
        } while (changed);
        for (auto* c : calls) {
            Id fn = callee(*c);
            if (!helpers.count(fn) || !nodes.count(fn)) continue;
            auto* n = nodes.at(fn);
            ParamList* params = nullptr;
            if (kind(n, NodeKind::FunctionDeclaration)) params = &static_cast<FunctionDeclaration*>(n)->params;
            if (kind(n, NodeKind::ArrowFunction)) params = &static_cast<ArrowFunction*>(n)->params;
            if (!params) continue;
            for (std::size_t i = 0; i < params->size() && i < c->arguments.size(); ++i) {
                auto* p = (*params)[i].get();
                if (p && reference(c->arguments[i].get()))
                    link(p->nodeId, root(c->arguments[i].get()));
            }
        }
    }

    Id callee(CallExpr& c) const {
        const Id key = binding(c.callee.get());
        auto it = arrowBindings.find(key);
        return it == arrowBindings.end() ? key : it->second;
    }

    void aliasesOf(Node* n) {
        if (kind(n, NodeKind::VariableDeclarator)) {
            auto& v = static_cast<VariableDeclarator&>(*n);
            aliasValue(v.nodeId, v.init.get());
            if (Id original = binding(unwrap(v.init.get())); handles.count(original)) {
                handles[v.nodeId] = handles[original];
                link(v.nodeId, original);
            }
        } else if (kind(n, NodeKind::AssignmentExpr)) {
            auto& a = static_cast<AssignmentExpr&>(*n);
            aliasValue(root(a.target.get()), a.value.get());
        } else if (kind(n, NodeKind::CallExpr)) {
            auto& c = static_cast<CallExpr&>(*n);
            auto* m = member(c);
            if (m && isMutatingMethod(m->property)) {
                for (auto& a : c.arguments) aliasValue(root(m->object.get()), a.get());
            }
        }
    }

    bool inside(Id id, Node* outer) const {
        auto iter = nodes.find(id);
        if (iter == nodes.end()) return false;
        auto* n = iter->second;
        return n->span.file == outer->span.file &&
               n->span.begin.offset >= outer->span.begin.offset &&
               n->span.end.offset <= outer->span.end.offset;
    }

    void checkClosure(CallExpr& call, ArrowFunction& arrow, Job& job, bool async) {
        auto* m = member(call);
        const bool indexed = m->property == "for" && !arrow.params.empty() && arrow.params[0];
        const Id indexId = indexed ? arrow.params[0]->nodeId : 0;
        std::vector<Node*> body;
        std::function<void(Node*)> visit = [&](Node* node) {
            if (!node) return;
            body.push_back(node);
            children(*node, visit);
        };
        visit(arrow.body.get());
        Ids writes;
        std::vector<Identifier*> captures;
        for (Node* n : body) {
            if (auto* t = target(n)) {
                const Id decl = binding(base(t));
                const Id id = storage(decl);
                if (indexId && decl == indexId)
                    problem(n, "CP3921", "cannot modify the parallel iteration index",
                            "Use a separate local for arithmetic and keep the original index for writes");
                if (id && !inside(id, &arrow)) {
                    if (indexed && kind(t, NodeKind::IndexExpr)) {
                        auto& ix = static_cast<IndexExpr&>(*t);
                        auto* type = ix.object ? sema.typeOf(ix.object->nodeId) : nullptr;
                        if ((type && !type->parts.empty() && type->parts[0].kind == TypeKind::Boolean) ||
                            binding(ix.index.get()) != indexId ||
                            !kind(ix.object.get(), NodeKind::Identifier) || !array(ix.object.get())) {
                            problem(t, "CP3921", "cannot prove these indexed writes are independent",
                                    "Write a direct array slot using this loop's unchanged index");
                        }
                        writes.insert(id);
                    } else {
                        problem(t, "CP3921", "a parallel closure may not modify captured storage through an alias",
                                "Return a value or write an independent slot in a parallel for loop");
                    }
                }
            }
            if (kind(n, NodeKind::Identifier)) {
                Id decl = binding(n);
                if (decl && !inside(decl, &arrow) && sema.symbols.count(decl) &&
                    !sema.symbols.at(decl).isFunction)
                    captures.push_back(static_cast<Identifier*>(n));
            }
            if (kind(n, NodeKind::CallExpr)) {
                auto& helper = static_cast<CallExpr&>(*n);
                auto* hm = member(helper);
                if (hm && nameOf(hm->object.get()) == "parallel" && isJob(hm->property)) {
                    problem(n, "CP3922", "pool closures cannot start asynchronous parallel jobs",
                            "Use syncParallel inside a synchronous pool closure");
                }
                checkArguments(helper, &arrow, nullptr);
            }
        }
        for (auto* id : captures) {
            Id key = storage(binding(id));
            const bool write = writes.count(key) != 0;
            job.captures[key] |= write;
            if (array(id)) sema.parallelCaptures[call.nodeId][id->name] |= write;
            if (async && !array(id)) indirectStorage.insert(key);
            if (!write) continue;
            Node* p = parents[id->nodeId];
            if (kind(p, NodeKind::IndexExpr)) {
                auto& ix = static_cast<IndexExpr&>(*p);
                if (ix.object.get() == id && binding(ix.index.get()) == indexId) continue;
            }
            if (kind(p, NodeKind::MemberExpr) &&
                static_cast<MemberExpr*>(p)->property == "length") continue;
            problem(id, "CP3921", "reading '" + id->name +
                    "' may overlap a write by another parallel iteration",
                    "Read only this iteration's slot or use a separate read-only input array");
        }
    }

    // Passing captured memory to a helper is safe only if its parameter
    // summary proves it cannot mutate or retain that memory. This includes
    // indirect writes in helpers reached through another helper.
    void checkArguments(CallExpr& c, ArrowFunction* closure, State* state) {
        auto* m = member(c);
        if (m && isParallelRoot(m->object.get())) return;
        const auto* fx = sema.effectsOf(callee(c));
        const std::string receiver = m ? nameOf(m->object.get()) : "";
        if (receiver == "console" || receiver == "Promise" || receiver == "Math") return;
        for (std::size_t i = 0; i < c.arguments.size(); ++i) {
            auto* arg = c.arguments[i].get();
            auto* id = base(arg);
            if (!id || !reference(arg)) continue;
            const Id key = root(arg);
            if (!key) continue;
            if (fx && i < fx->paramEffects.size() &&
                !(fx->paramEffects[i] & (ParamEffect::kMayEscape | ParamEffect::kMayMutate)))
                continue;
            if (closure && !inside(key, closure)) {
                problem(arg, "CP3922", "cannot prove that the call leaves captured '" +
                        id->name + "' unchanged", "Use a read-only helper or pass independent values");
            } else if (state && borrowers.count(key)) {
                // The helper's submission is registered when it starts.
                // Its own access checks protect the body. Passing the
                // argument itself does not mutate the data.
                if (invalidates[callee(c)].count(key) &&
                    (!fx || i >= fx->paramEffects.size() ||
                     !(fx->paramEffects[i] & ParamEffect::kMayMutate))) continue;
                checkAccess(*state, arg, id, true, false);
            }
        }
    }

    void requireImport(Node* site, const std::string& name) {
        if (imports.count(name)) return;
        const std::string code = "import { " + name + " } from \"std/concurrency\";";
        problem(site, "CP3920", "'" + name + "' needs an explicit import",
                "Add " + code, DiagnosticEdit{1, 1, 1, 1, code + "\n"});
    }

    std::optional<DiagnosticEdit> guardStatement(const Node& site, const std::string& test) {
        const auto* parent = parents[site.nodeId];
        if (!parent || parent->kind != NodeKind::expressionstatement ||
            !parent->span.valid() || parent->span.begin.line != parent->span.end.line) return {};
        const auto& span = parent->span;
        auto text = std::string(span.file->slice(span));
        if (!text.ends_with(';')) text += ";";
        return DiagnosticEdit{span.begin.line, span.begin.column, span.end.line, span.end.column,
                              "if (" + test + ") { " + text + " }"};
    }

    void classify(CallExpr& c) {
        auto* m = member(c);
        if (!m) return;
        const std::string receiver = nameOf(m->object.get());
        if (m->object && (m->property == "return" || m->property == "reject")) {
            const auto* type = sema.typeOf(m->object->nodeId);
            if (type && type->name == "$workerRequest" && !sema.safeWorkerReplies.count(c.nodeId)) {
                const auto name = receiver.empty() ? "request" : receiver;
                problem(&c, "CP3944", "This retained request may already be settled",
                        "Check if (!" + name + ".settled) immediately before replying. "
                        "Recheck after awaiting or calling code that may answer it.",
                        receiver.empty() ? std::nullopt : guardStatement(c, "!" + name + ".settled"));
                return;
            }
        }
        if (isParallelRoot(m->object.get())) {
            requireImport(m->object.get(), receiver);
            if (!isJob(m->property)) return;
            Job job{&c, 0, receiver + "." + m->property, {}};
            const bool async = receiver == "parallel";
            if ((m->property == "map" || m->property == "reduce") && !c.arguments.empty()) {
                std::size_t i = m->property == "map" ? 0 : 1;
                if (i < c.arguments.size()) {
                    auto* input = c.arguments[i].get();
                    if (Id key = root(input); key && reference(input)) {
                        job.captures[key] = false;
                        if (array(input) && !nameOf(input).empty())
                            sema.parallelCaptures[c.nodeId][nameOf(input)] = false;
                        else if (async) indirectStorage.insert(key);
                    }
                }
            }
            for (auto& arg : c.arguments) {
                if (kind(arg.get(), NodeKind::ArrowFunction))
                    checkClosure(c, static_cast<ArrowFunction&>(*arg), job, async);
            }
            if (async) {
                for (auto [key, write] : job.captures) {
                    borrowers[key].insert(c.nodeId);
                    invalidates[owners[c.nodeId]].insert(key);
                }
            }
            jobs.emplace(c.nodeId, std::move(job));
        } else {
            const auto it = handles.find(binding(m->object.get()));
            if (it == handles.end()) return;
            if ((it->second == "Worker" && m->property == "request") ||
                (it->second == "WorkerPool" && m->property == "run"))
                jobs.emplace(c.nodeId, Job{&c, root(m->object.get()), receiver + "." + m->property, {}});
        }
    }

    bool asyncJob(Id job) const {
        auto it = jobs.find(job);
        return it != jobs.end() && it->second.label.find("syncParallel.") != 0;
    }

    static DiagnosticEdit insertAt(const SourceSpan& span, std::string text) {
        return {span.begin.line, span.begin.column, span.begin.line, span.begin.column, std::move(text)};
    }

    void outstanding(Id key, Node* exit) {
        auto& job = jobs.at(key);
        const std::string message = "unawaited " + job.label + " task from line " +
            std::to_string(job.source->span.begin.line) +
            (exit ? " can reach the exit on line " + std::to_string(exit->span.begin.line) : "");
        const std::string hint = "Await it on every path, or await Promise.allSettled([...]) for multiple tasks";
        auto* p = parents[job.source->nodeId];
        bool direct = kind(p, NodeKind::expressionstatement);
        if (scope && nodes.count(scope)) {
            auto* fn = nodes.at(scope);
            direct = direct && ((kind(fn, NodeKind::ArrowFunction) && static_cast<ArrowFunction*>(fn)->isAsync) ||
                                 (kind(fn, NodeKind::FunctionDeclaration) && static_cast<FunctionDeclaration*>(fn)->isAsync) ||
                                 (kind(fn, NodeKind::MethodDeclaration) && static_cast<MethodDeclaration*>(fn)->isAsync));
        }
        problem(job.source, "CP3923", message, hint,
                direct ? std::optional{insertAt(job.source->span, "await ")} : std::nullopt);
    }

    void checkAccess(State& state, Node* site, Identifier* id, bool mutate, bool canGuard) {
        if (!id) return;
        const Id key = storage(binding(id));
        if (!borrowers.count(key)) return;
        bool uncertain = false;
        for (Id borrower : borrowers[key]) {
            auto& job = jobs.at(borrower);
            if (!mutate && !job.captures.at(key)) continue;
            if (state.pending.count(borrower)) {
                problem(site, "CP3924", std::string("cannot ") + (mutate ? "modify" : "read") +
                        " '" + id->name + "' while " + job.label + " from line " +
                        std::to_string(job.source->span.begin.line) + " borrows its storage",
                        "Await every task using this value before accessing it here");
                return;
            }
            if (owners[borrower] != scope) uncertain = true;
        }
        // May-alias groups are suitable for finding conflicts but *not* for
        // proving availability: two fields of an object may be different
        // arrays. Only trust a check of the very binding being used.
        if (!uncertain) return;
        const bool registered = array(id) && !indirectStorage.count(key);
        const bool checked = registered && state.idle.count(binding(id));
        // A callback that resumes after a wait can observe a new borrower.
        // Guard the actual receiver at the write, never a captured copy of
        // the answer. Direct code after a proven join never reaches here.
        if (mutate && canGuard && registered && (canCatch || checked)) {
            sema.parallelCheckedWrites.insert(id->nodeId);
            return;
        }
        if (checked) return;
        const std::string condition = "parallel.isIdle(" + id->name + ")";
        const auto edit = registered ? guardStatement(*site, condition) : std::nullopt;
        std::string hint = "Avoid sharing this capture with another callback";
        if (registered) hint = "Revalidate with if (" + condition + ") immediately before access, "
                              "or await parallel.whenIdle(" + id->name + ") after suspension";
        if (mutate && canGuard && registered) hint += ", or handle ParallelAccessError in try/catch";
        problem(site, "CP3925", "another callback may be using '" + id->name +
                "' in a parallel task", hint, edit);
    }

    void invalidation(CallExpr& call, State& state) {
        auto* m = member(call);
        if (m && isParallelRoot(m->object.get())) return;
        if (m && array(m->object.get()) && isMutatingMethod(m->property) &&
            m->property != "sort" && m->property != "parallelSort") return;
        const Id fn = callee(call);
        if (auto* effects = sema.effectsOf(fn); effects && effects->pure && invalidates[fn].empty()) return;
        if (!fn || !sema.effectsOf(fn) || dynamicFunctions.count(fn)) {
            state.idle.clear();
            return;
        }
        for (auto it = state.idle.begin(); it != state.idle.end();) {
            if (invalidates[fn].count(storage(*it))) it = state.idle.erase(it);
            else ++it;
        }
    }

    Join joined(Expr* expr, const State& state) const {
        auto* e = unwrap(expr);
        if (!e) return {};
        if (asyncJob(e->nodeId)) return {{e->nodeId}, {e->nodeId}, false, false};
        if (auto it = state.joins.find(binding(e)); it != state.joins.end())
            return it->second;
        if (kind(e, NodeKind::ArrayLiteral)) {
            Join list;
            list.list = true;
            for (auto& item : static_cast<ArrayLiteral&>(*e).elements) {
                auto j = joined(item.get(), state);
                if (j.list) continue;  // promise combinators do not flatten arrays
                list.success.insert(j.success.begin(), j.success.end());
                const auto settled = j.infallible ? j.success : common(j.success, j.failure);
                list.failure.insert(settled.begin(), settled.end());
            }
            return list;
        }
        if (kind(e, NodeKind::CallExpr)) {
            auto& c = static_cast<CallExpr&>(*e);
            auto* m = member(c);
            if (!m || nameOf(m->object.get()) != "Promise" || c.arguments.size() != 1)
                return {};
            auto args = joined(c.arguments.front().get(), state);
            if (!args.list) return {};
            if (m->property == "allSettled") return {args.failure, {}, false, true};
            if (m->property == "all") return {args.success, {}, false, false};
            if (m->property == "any") return {{}, args.failure, false, false};
        }
        return {};
    }

    void bindTask(Id decl, Expr* expr, State& state) const {
        auto j = joined(expr, state);
        if (!j.success.empty() || !j.failure.empty() || j.infallible)
            state.joins[decl] = std::move(j);
        else state.joins.erase(decl);
    }

    void loseList(Expr* expr, State& state) {
        Id key = root(expr);
        for (auto it = state.joins.begin(); it != state.joins.end();) {
            if (it->second.list && storage(it->first) == key) it = state.joins.erase(it);
            else ++it;
        }
    }

    Id idleCheck(Expr* e, const std::string& method) {
        if (!kind(e, NodeKind::CallExpr)) return 0;
        auto& c = static_cast<CallExpr&>(*e);
        auto* m = member(c);
        if (m && nameOf(m->object.get()) == "parallel" &&
            m->property == method && c.arguments.size() == 1 &&
            array(c.arguments.front().get()) && kind(c.arguments.front().get(), NodeKind::Identifier))
            return binding(c.arguments.front().get());
        return 0;
    }

    void await(AwaitExpr& a, State& state) {
        auto* e = unwrap(a.argument.get());
        step(e, state);
        state.idle.clear();
        auto proof = joined(e, state);
        if (proof.list) proof = {};
        if (exceptional && !proof.infallible) {
            State rejected = state;
            for (Id job : proof.failure) rejected.pending.erase(job);
            *exceptional = merge(*exceptional, rejected);
        }
        for (Id job : proof.success) state.pending.erase(job);
        if (Id id = idleCheck(e, "whenIdle")) state.idle.insert(id);
    }

    void call(CallExpr& c, State& state) {
        auto* m = member(c);
        if (m && !isParallelRoot(m->object.get())) {
            Id owner = root(m->object.get());
            if ((m->property == "close" || m->property == "terminate") &&
                owner && handles.count(binding(m->object.get())) &&
                handles.at(binding(m->object.get())) == "Worker") {
                for (Id job : state.pending) {
                    if (jobs.at(job).owner == owner)
                        problem(&c, "CP3926", "cannot " + m->property + " this worker with an outstanding request from line " +
                            std::to_string(jobs.at(job).source->span.begin.line),
                            "Await each request before shutdown, or await Promise.allSettled([...])");
                }
            }
        }
        if (!m || !isParallelRoot(m->object.get())) step(c.callee.get(), state);
        // These queries only touch registry metadata, so asking whether
        // an exclusively reserved array is available is itself safe.
        const bool querying = idleCheck(&c, "isIdle") || idleCheck(&c, "whenIdle");
        if (!querying) for (auto& arg : c.arguments) step(arg.get(), state);
        if (auto* t = target(&c)) {
            loseList(t, state);
            checkAccess(state, &c, base(t), true, kind(t, NodeKind::Identifier));
        }
        if (!m || nameOf(m->object.get()) != "Promise") {
            for (auto& arg : c.arguments) if (array(arg.get())) loseList(arg.get(), state);
        }
        checkArguments(c, nullptr, &state);
        invalidation(c, state);
        if (exceptional) {
            auto* fx = sema.effectsOf(callee(c));
            if (fx && fx->mayThrow && !fx->isAsync)
                *exceptional = merge(*exceptional, state);
        }
        if (auto it = jobs.find(c.nodeId); it != jobs.end()) {
            for (auto [key, write] : it->second.captures) {
                for (Id job : state.pending) {
                    const auto& other = jobs.at(job);
                    auto prior = other.captures.find(key);
                    if (prior != other.captures.end() && (write || prior->second))
                        problem(&c, "CP3924", "overlapping parallel tasks cannot share an exclusive capture",
                                "Await the task from line " + std::to_string(other.source->span.begin.line) +
                                " before starting this operation");
                }
                if (asyncJob(c.nodeId)) {
                    for (auto i = state.idle.begin(); i != state.idle.end();) {
                        if (storage(*i) == key) i = state.idle.erase(i);
                        else ++i;
                    }
                }
            }
            if (asyncJob(c.nodeId)) state.pending.insert(c.nodeId);
        }
    }

    void endPath(Node* n, State& state) {
        if (state.reachable) for (Id task : state.pending) outstanding(task, n);
        state.reachable = false;
    }

    void tryStatement(TryStatement& t, State& state) {
        // Abrupt exits still execute finally. Collect each kind separately:
        // a pending obligation on a returning path cannot be discharged by
        // an await in the normal continuation *after* this try statement.
        State thrown = State::dead(), returned = State::dead();
        State broken = State::dead(), continued = State::dead();
        auto* outerReturn = returns;
        auto* outerBreak = breaks;
        auto* outerContinue = continues;
        auto* outerThrow = exceptional;
        const bool caught = canCatch;
        if (t.finallyBlock) {
            returns = &returned;
            breaks = &broken;
            continues = &continued;
        }
        exceptional = &thrown;
        canCatch = caught || t.handler != nullptr;
        step(t.tryBlock.get(), state);
        canCatch = caught;
        if (t.handler) {
            State error = std::exchange(thrown, State::dead());
            error.idle.clear();
            step(t.handler->body.get(), error);
            state = merge(state, error);
        }
        exceptional = outerThrow;
        returns = outerReturn;
        breaks = outerBreak;
        continues = outerContinue;
        auto forward = [&](State& path, State* destination) {
            if (!path.reachable) return;
            step(t.finallyBlock.get(), path);
            if (!path.reachable) return;
            if (destination) *destination = merge(*destination, path);
            else endPath(&t, path);
        };
        forward(returned, returns);
        forward(broken, breaks);
        forward(continued, continues);
        forward(thrown, exceptional);
        step(t.finallyBlock.get(), state);
    }

    void loop(Node* n, Node* condition, Node* body, Node* update, State& state,
              bool atLeastOnce = false) {
        State exit = State::dead(), next = State::dead();
        auto* oldBreak = std::exchange(breaks, &exit);
        auto* oldContinue = std::exchange(continues, &next);
        // A condition established outside the loop may be stale on reentry.
        state.idle.clear();
        if (!atLeastOnce) step(condition, state);
        State inner = state;
        step(body, inner);
        inner = merge(std::move(inner), next);
        step(update, inner);
        if (atLeastOnce) step(condition, inner);
        if (inner.reachable) {
            for (Id task : inner.pending) {
                if (!state.pending.count(task)) outstanding(task, n);
            }
        }
        state = merge(atLeastOnce ? inner : merge(state, inner), exit);
        state.idle.clear();
        breaks = oldBreak;
        continues = oldContinue;
    }

    void step(Node* n, State& state) {
        if (!n || !state.reachable || isFunction(n)) return;
        switch (n->kind) {
            case NodeKind::VariableDeclarator: {
                auto& d = static_cast<VariableDeclarator&>(*n);
                step(d.init.get(), state);
                if (kind(d.id.get(), NodeKind::Identifier))
                    bindTask(d.nodeId, d.init.get(), state);
                return;
            }
            case NodeKind::Identifier:
                checkAccess(state, n, static_cast<Identifier*>(n), false, false);
                return;
            case NodeKind::CallExpr:
                call(static_cast<CallExpr&>(*n), state);
                return;
            case NodeKind::AwaitExpr:
                await(static_cast<AwaitExpr&>(*n), state);
                return;
            case NodeKind::AssignmentExpr:
            case NodeKind::UpdateExpr: {
                auto* t = target(n);
                if (kind(n, NodeKind::AssignmentExpr))
                    step(static_cast<AssignmentExpr&>(*n).value.get(), state);
                if (kind(t, NodeKind::IndexExpr))
                    step(static_cast<IndexExpr&>(*t).index.get(), state);
                auto* id = base(t);
                if (kind(t, NodeKind::Identifier) && kind(n, NodeKind::AssignmentExpr)) {
                    bindTask(binding(id), static_cast<AssignmentExpr&>(*n).value.get(), state);
                } else loseList(t, state);
                const bool guarded = kind(t, NodeKind::IndexExpr) &&
                    static_cast<IndexExpr&>(*t).object.get() == id;
                checkAccess(state, n, id, true, guarded);
                if (kind(t, NodeKind::Identifier)) state.idle.erase(binding(id));
                return;
            }
            case NodeKind::IfStatement:
            case NodeKind::ConditionalExpr: {
                Expr* cond;
                Node *yes, *no;
                if (kind(n, NodeKind::IfStatement)) {
                    auto& branch = static_cast<IfStatement&>(*n);
                    cond = branch.condition.get();
                    yes = branch.thenBranch.get();
                    no = branch.elseBranch.get();
                } else {
                    auto& branch = static_cast<ConditionalExpr&>(*n);
                    cond = branch.condition.get();
                    yes = branch.whenTrue.get();
                    no = branch.whenFalse.get();
                }
                step(cond, state);
                State other = state;
                if (Id key = idleCheck(cond, "isIdle")) state.idle.insert(key);
                if (kind(cond, NodeKind::UnaryExpr)) {
                    auto& unary = static_cast<UnaryExpr&>(*cond);
                    if (unary.op == UnaryOp::Not) {
                        if (Id key = idleCheck(unary.operand.get(), "isIdle")) other.idle.insert(key);
                    }
                }
                step(yes, state);
                step(no, other);
                state = merge(state, other);
                return;
            }
            case NodeKind::LogicalExpr: {
                auto& e = static_cast<LogicalExpr&>(*n);
                step(e.left.get(), state);
                State other = state;
                step(e.right.get(), other);
                state = merge(state, other);
                return;
            }
            case NodeKind::ReturnStatement:
                step(static_cast<ReturnStatement&>(*n).argument.get(), state);
                if (returns) {
                    *returns = merge(*returns, state);
                    state.reachable = false;
                } else endPath(n, state);
                return;
            case NodeKind::ThrowStatement:
                step(static_cast<ThrowStatement&>(*n).argument.get(), state);
                if (exceptional) {
                    *exceptional = merge(*exceptional, state);
                    state.reachable = false;
                } else endPath(n, state);
                return;
            case NodeKind::TryStatement: {
                tryStatement(static_cast<TryStatement&>(*n), state);
                return;
            }
            case NodeKind::WhileStatement: {
                auto& w = static_cast<WhileStatement&>(*n);
                loop(n, w.condition.get(), w.body.get(), nullptr, state);
                return;
            }
            case NodeKind::DoWhileStatement: {
                auto& w = static_cast<DoWhileStatement&>(*n);
                loop(n, w.condition.get(), w.body.get(), nullptr, state, true);
                return;
            }
            case NodeKind::ForStatement: {
                auto& f = static_cast<ForStatement&>(*n);
                step(f.init.get(), state);
                loop(n, f.condition.get(), f.body.get(), f.update.get(), state);
                return;
            }
            case NodeKind::ForOfStatement: {
                auto& f = static_cast<ForOfStatement&>(*n);
                step(f.right.get(), state);
                loop(n, nullptr, f.body.get(), nullptr, state);
                return;
            }
            case NodeKind::ForInStatement: {
                auto& f = static_cast<ForInStatement&>(*n);
                step(f.right.get(), state);
                loop(n, nullptr, f.body.get(), nullptr, state);
                return;
            }
            case NodeKind::BreakStatement:
                if (breaks) *breaks = merge(*breaks, state);
                state.reachable = false;
                return;
            case NodeKind::ContinueStatement:
                if (continues) *continues = merge(*continues, state);
                state.reachable = false;
                return;
            case NodeKind::SwitchStatement: {
                auto& sw = static_cast<SwitchStatement&>(*n);
                step(sw.discriminant.get(), state);
                State exit = State::dead();
                auto* previous = std::exchange(breaks, &exit);
                State branch = State::dead();
                bool hasDefault = false;
                for (auto& c : sw.cases) {
                    if (!c) continue;
                    branch = merge(branch, state);
                    if (c->isDefault) hasDefault = true;
                    step(c.get(), branch);
                }
                if (!hasDefault) branch = merge(branch, state);
                state = merge(branch, exit);
                breaks = previous;
                return;
            }
            default:
                children(*n, [&](Node* child) { step(child, state); });
        }
    }

    void checkWorker(const ArrowFunction& entry) {
        if (entry.params.size() != 1 || !entry.params[0]) return;
        const auto& p = *entry.params[0];
        const auto* type = p.type ? sema.typeOf(p.type->nodeId) : nullptr;
        if (!type || type->name != "Thread" || type->parts.size() != 5) return;
        const auto name = nameOf(p.name.get());
        if (name.empty()) return;
        RequestFlow flow(sema.safeWorkerReplies, [&](const Node& n,
                         const std::string& code, const std::string& message) {
            if (!reported.emplace(n.nodeId, code).second) return;
            std::optional<DiagnosticEdit> edit;
            if (code == "CP3944" && n.kind == NodeKind::CallExpr) {
                const auto& call = static_cast<const CallExpr&>(n);
                if (call.callee && call.callee->kind == NodeKind::MemberExpr) {
                    const auto receiver = nameOf(static_cast<const MemberExpr&>(*call.callee).object.get());
                    if (!receiver.empty()) edit = guardStatement(n, "!" + receiver + ".settled");
                }
            }
            emit(code.c_str(), n.span, message, {}, std::move(edit));
        });
        flow.check(entry, name, !type->parts[2].isVoid(), !type->parts[4].isVoid());
    }

    void run(Program& program) {
        index(&program, nullptr, 0);
        for (auto [id,n] : nodes) {
            aliasesOf(n);
            if (kind(n, NodeKind::ArrowFunction) &&
                (kind(parents[id], NodeKind::NewExpr) || kind(parents[id], NodeKind::ExportDeclaration)))
                checkWorker(static_cast<const ArrowFunction&>(*n));
        }
        aliasParameters();
        for (auto [id,n] : nodes) {
            if (kind(n, NodeKind::NewExpr)) {
                auto* ctor = static_cast<NewExpr&>(*n).callee.get();
                if (nameOf(ctor) == "WorkerPool") requireImport(ctor, "WorkerPool");
            }
            if (!kind(n, NodeKind::CallExpr)) continue;
            auto& c = static_cast<CallExpr&>(*n);
            classify(c);
            if (!jobs.count(id) && !callee(c)) dynamicFunctions.insert(owners[id]);
        }
        // Propagate potential borrow acquisition through local helpers. A
        // helper starting unrelated work preserves other validation facts.
        bool changed;
        do {
            changed = false;
            for (const auto& [id,fx] : sema.functionEffects) {
                for (Id fn : fx.callees) {
                    if (dynamicFunctions.count(fn))
                        changed |= dynamicFunctions.insert(id).second;
                    for (Id key : invalidates[fn]) changed |= invalidates[id].insert(key).second;
                }
            }
        } while (changed);
        State top;
        step(&program, top);
        endPath(nullptr, top);
        for (auto [id,n] : nodes) {
            if (!isFunction(n)) continue;
            // Closures executed by the scheduler are checked at submission
            // (including independent-index proofs), not as loop callbacks.
            if (auto* p = parents[id]; p && jobs.count(p->nodeId) && !jobs[p->nodeId].owner)
                continue;
            scope = id;
            State fn;
            children(*n, [&](Node* child) { step(child, fn); });
            endPath(nullptr, fn);
        }
    }
};

}  // namespace

void checkFlow(Program& program, SemaResult& sema, const FlowReport& report) {
    Flow(sema, report).run(program);
}

}  // namespace cp3::parallel_detail
