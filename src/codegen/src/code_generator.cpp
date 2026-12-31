// =============================================================================
// src/codegen/src/code_generator.cpp - codegen entry + module assembly
// (STYLE.md §8).
//
// Owns the frozen `CodeGenerator::generate` boundary (cp3/codegen.hpp), the
// `Generator` constructor/diagnostic helpers, and the top-level emit walk
// (`Generator::run`). The generated module assembly (the .hpp/.cpp writer and
// the synthesized helper block + `main()`) lives in support/module_writer.cpp.
// A construct with no lowering reports a stage diagnostic and emits a
// compilable stub; the generator never throws. Repeated diagnostics for the
// same nodeId are deduplicated.
// =============================================================================
#include "detail/generator/generator.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "cp3/codegen.hpp"
#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/class/virtual_set.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/helper_blocks.h"
#include "detail/class/structural_walk.h"
#include "detail/generator/mangle.h"
#include "support/int/loop_proof.h"

namespace cp3 {

using namespace detail;

namespace {

// One source span (file + offsets), for the frame-containment test below.
struct FrameSpan {
    const SourceFile* file = nullptr;
    std::uint32_t begin = 0;
    std::uint32_t end = 0;
};

bool spanContains(const FrameSpan& outer, const FrameSpan& inner) {
    return outer.file == inner.file && inner.begin >= outer.begin &&
           inner.end <= outer.end;
}

// One use of a top-level binding: its span and the declarator id of the
// binding it resolves to (the key the per-binding demoted set is spelled
// with in `GeneratorState::demotedModuleBindings_`).
struct BindingUse {
    FrameSpan span;
    std::uint32_t binding = 0;
};

// The demotion scan behind `decideModuleScope`: records every function /
// arrow frame span in the unit and every use (read or write) that sema
// resolves to a top-level binding, tagged with that binding's declarator
// id. A use counts as a frame reference when its span lies inside a
// frame span - span containment, not walk depth, so parameter defaults are
// frame references too (the structural walk visits defaults in the
// enclosing frame, but a default evaluates at call time against module
// scope). Fail-closed (`bad`): an export anywhere, a class member kind the
// scan below does not model, a frame or tracked use with no valid span, or
// an unresolved READ identifier spelled like a top-level binding. Class
// declarations are frames: the structural walk does not descend class
// bodies, so `scanClass` walks every member it models (decorators,
// heritage expression, computed keys, field initializers, parameter
// defaults, and constructor/method/accessor/static-block bodies) under a
// frame span covering the whole class declaration, which makes every
// recorded use inside the class a frame reference - constructors and
// methods are emitted at namespace scope and cannot name a `main` local,
// and field initializers / static blocks run at construction or static
// initialization, equally unable to. Any member kind outside that list
// poisons the scan (`bad`), as do AsExpr/NonNullExpr anywhere (the walk
// does not descend them, class bodies included). Write targets are the exception: sema
// publishes `resolvedBindings` only for reads (its assignment/update
// target paths record types, never bindings), so routing writes through
// the read path flagged every top-level assignment/update target as an
// unresolved top name and poisoned the whole scan. `writeIdentifier`
// below instead matches an unrecorded write target by name against the
// top declarators: a shadow write spelled like a top binding is recorded
// as a use of that binding (over-approximate - it can only keep the
// binding global, never demote it wrongly), and a write no top declarator
// spells is a local/parameter write by construction.
class ModuleFrameScan final : public StructuralWalk {
public:
    // `bindingOf` maps each top-level identifier binding's sema ids (its
    // declarator id and its identifier id - sema keys `resolvedBindings` by
    // one or the other depending on the binding kind) to the declarator id.
    // `topWriteDecls` maps each top-level identifier name to its
    // declarator ids (several for a repeated `var`), for write targets.
    ModuleFrameScan(const SemaResult& sema,
                    const std::unordered_map<std::uint32_t, std::uint32_t>& bindingOf,
                    const std::unordered_set<std::string>& topNames,
                    const std::unordered_map<std::string,
                                             std::vector<std::uint32_t>>& topWriteDecls)
        : sema_(sema),
          bindingOf_(bindingOf),
          topNames_(topNames),
          topWriteDecls_(topWriteDecls) {}

    bool bad() const { return bad_; }
    const std::vector<FrameSpan>& frames() const { return frames_; }
    const std::vector<BindingUse>& uses() const { return uses_; }

protected:
    bool onNode(const Node& n) override {
        switch (n.kind) {
            case NodeKind::FunctionDeclaration:
            case NodeKind::ArrowFunction: {
                if (!n.span.valid() || !n.span.file) {
                    bad_ = true;
                    break;
                }
                frames_.push_back(FrameSpan{n.span.file, n.span.begin.offset,
                                            n.span.end.offset});
                // Destructured/rest parameters: the walk visits only
                // plain (non-pattern) defaults, never pattern defaults
                // or computed keys, so a top-level read hiding there
                // would be invisible and the binding would wrongly
                // demote. Fail closed on any non-identifier parameter.
                const ParamList& params =
                    n.kind == NodeKind::ArrowFunction
                        ? static_cast<const ArrowFunction&>(n).params
                        : static_cast<const FunctionDeclaration&>(n).params;
                for (const auto& p : params) {
                    if (p && p->name &&
                        p->name->kind != NodeKind::Identifier) {
                        bad_ = true;
                    }
                }
                break;
            }
            case NodeKind::TryStatement: {
                const auto& ts = static_cast<const TryStatement&>(n);
                // The walk collects only the handler param's bound names,
                // never its pattern defaults/computed keys: same poison
                // as destructured parameters above.
                if (ts.handler && ts.handler->param &&
                    ts.handler->param->kind != NodeKind::Identifier) {
                    bad_ = true;
                }
                break;
            }
            case NodeKind::ClassDeclaration:
                // The structural walk returns without descending a class,
                // so scan the modeled members here (see scanClass). The
                // outer visit then falls through its default arm and does
                // not walk the class a second time.
                scanClass(static_cast<const ClassDeclaration&>(n));
                break;
            case NodeKind::ExportDeclaration:
            // The structural walk does not descend into assertions, so a
            // frame reference hidden under `as`/`!` would be invisible and
            // the binding would wrongly demote (the namespace-scope function
            // then names a main-local that does not exist). Fail closed.
            case NodeKind::AsExpr:
            case NodeKind::NonNullExpr:
            case NodeKind::EnumDeclaration:
                bad_ = true;
                break;
            default:
                break;
        }
        return false;
    }

    void readIdentifier(const Identifier& id) override {
        const auto binding = sema_.resolvedBindings.find(id.nodeId);
        if (binding == sema_.resolvedBindings.end()) {
            if (topNames_.count(id.name) != 0) bad_ = true;
            return;
        }
        recordUse(id, binding->second);
    }

    void writeIdentifier(const Identifier& id) override {
        const auto binding = sema_.resolvedBindings.find(id.nodeId);
        if (binding != sema_.resolvedBindings.end()) {
            recordUse(id, binding->second);
            return;
        }
        // Unrecorded write target (the normal case - see the class
        // comment): match by name against the top declarators. Recording
        // a shadow write as a top use over-approximates toward keeping
        // the binding global, which is the fail-closed direction.
        const auto decls = topWriteDecls_.find(id.name);
        if (decls == topWriteDecls_.end()) return;
        if (!id.span.valid() || !id.span.file) {
            bad_ = true;
            return;
        }
        for (const std::uint32_t decl : decls->second) {
            uses_.push_back(BindingUse{{id.span.file, id.span.begin.offset,
                                        id.span.end.offset},
                                       decl});
        }
    }

private:
    // Parameter defaults under a class frame: walk each default (a read
    // there is a frame reference by span containment, exactly as for
    // function frames), and poison on a non-identifier parameter, whose
    // pattern defaults/computed keys the walk never visits - the same
    // fail-closed rule the FunctionDeclaration/ArrowFunction arm applies.
    void scanParams(const ParamList& params) {
        for (const auto& p : params) {
            if (!p) {
                bad_ = true;
                continue;
            }
            if (p->name && p->name->kind != NodeKind::Identifier) {
                bad_ = true;
            }
            if (p->defaultValue) walk(*p->defaultValue);
        }
    }

    void scanDecorators(const std::vector<ExprPtr>& decorators) {
        for (const auto& d : decorators) {
            if (d) {
                walk(*d);
            } else {
                bad_ = true;
            }
        }
    }

    void scanComputedKey(const ExprPtr& key, bool computed) {
        if (!computed) return;  // a plain member name, not a reference
        if (key) {
            walk(*key);
        } else {
            bad_ = true;
        }
    }

    // Walk one class declaration under a frame span covering the whole
    // declaration: every recorded use inside - heritage expression,
    // decorators, computed keys, field initializers, parameter defaults,
    // and constructor/method/accessor/static-block bodies - is then a
    // frame reference and keeps its binding global. Member kinds outside
    // the modeled set poison the scan; nested classes are handled by the
    // same onNode arm when the walk reaches them. Type nodes (heritage
    // types, member types, return types) carry no runtime reads - the
    // structural walk ignores them everywhere, `typeof` included, since
    // they emit no C++.
    void scanClass(const ClassDeclaration& c) {
        if (!c.span.valid() || !c.span.file) {
            bad_ = true;
            return;
        }
        frames_.push_back(FrameSpan{c.span.file, c.span.begin.offset,
                                    c.span.end.offset});
        scanDecorators(c.decorators);
        if (c.extendsExpr) walk(*c.extendsExpr);
        for (const auto& member : c.members) {
            if (!member) {
                bad_ = true;
                continue;
            }
            scanDecorators(member->decorators);
            switch (member->kind) {
                case NodeKind::PropertyDeclaration: {
                    const auto& p =
                        static_cast<const PropertyDeclaration&>(*member);
                    scanComputedKey(p.key, p.computed);
                    if (p.initializer) walk(*p.initializer);
                    break;
                }
                case NodeKind::MethodDeclaration: {
                    const auto& m =
                        static_cast<const MethodDeclaration&>(*member);
                    scanComputedKey(m.key, m.computed);
                    scanParams(m.params);
                    if (m.body) walk(*m.body);
                    break;
                }
                case NodeKind::ConstructorDeclaration: {
                    const auto& m =
                        static_cast<const ConstructorDeclaration&>(*member);
                    scanParams(m.params);
                    if (m.body) walk(*m.body);
                    break;
                }
                case NodeKind::AccessorDeclaration: {
                    const auto& m =
                        static_cast<const AccessorDeclaration&>(*member);
                    scanComputedKey(m.key, m.computed);
                    scanParams(m.params);
                    if (m.body) walk(*m.body);
                    break;
                }
                case NodeKind::StaticBlock: {
                    const auto& m = static_cast<const StaticBlock&>(*member);
                    if (m.body) walk(*m.body);
                    break;
                }
                default:
                    bad_ = true;
                    break;
            }
        }
    }

    void recordUse(const Identifier& id, std::uint32_t bindingId) {
        const auto decl = bindingOf_.find(bindingId);
        if (decl == bindingOf_.end()) return;
        if (!id.span.valid() || !id.span.file) {
            bad_ = true;
            return;
        }
        uses_.push_back(BindingUse{{id.span.file, id.span.begin.offset,
                                    id.span.end.offset},
                                   decl->second});
    }

    const SemaResult& sema_;
    const std::unordered_map<std::uint32_t, std::uint32_t>& bindingOf_;
    const std::unordered_set<std::string>& topNames_;
    const std::unordered_map<std::string, std::vector<std::uint32_t>>&
        topWriteDecls_;
    std::vector<FrameSpan> frames_;
    std::vector<BindingUse> uses_;
    bool bad_ = false;
};

// The per-binding demotion proof behind `decideModuleScope`. A top-level
// identifier binding may demote to a `main` local when no function/arrow
// frame in the unit references it (emission of a namespace-scope function
// body cannot see `main` locals, and the scan proves no body tries), no
// frame-0 use precedes its declaration (namespace scope hoists, a local
// does not), and no kept-global binding's initializer references it -
// transitively. The last condition is the init-order crux: a kept global's
// initializer is namespace-initialized (a static `const`) or assigned from
// a namespace declaration, never from a `main` local, so a binding it reads
// at frame 0 must itself stay global or the read would name a local that
// does not exist yet at that point. Edges are initializer reads at frame 0:
// a use inside the declarator's initializer span and outside every frame
// span (an arrow in an initializer evaluates its body later, and the frame
// rule already keeps its captures). Seeds are frame-referenced bindings,
// bindings used before their declaration, and destructuring declarators
// (never demoted - fail-closed as before); the closure propagates along
// edges from every kept binding. Class declarations do not short-circuit
// the scan: `ModuleFrameScan` treats each class as a frame (see its
// comment), so a top-level scalar no constructor, method, accessor,
// static block, field initializer, computed key, decorator, or heritage
// expression names demotes exactly as it would beside a function.
// Fail-closed (`complete == false`, demote nothing) on exports, a
// declarator with no binding name, an unplaceable declaration/initializer
// span, and every ambiguity `ModuleFrameScan` flags. `topDeclarators`
// counts identifier and pattern
// declarators alike, so the caller derives the unit-wide flag: it is false
// exactly when every top declarator demoted.
struct DemotableBindings {
    bool complete = false;
    std::unordered_set<std::uint32_t> demotable;
    std::size_t topDeclarators = 0;
};

DemotableBindings demotableModuleBindings(const Program& program,
                                          const SemaResult& sema) {
    DemotableBindings result;
    std::unordered_map<std::uint32_t, std::uint32_t> bindingOf;
    std::unordered_set<std::string> topNames;
    std::unordered_map<std::string, std::vector<std::uint32_t>> topWriteDecls;
    std::unordered_set<std::uint32_t> identifierDecls;
    std::unordered_set<std::uint32_t> patternDecls;
    std::unordered_map<std::uint32_t, FrameSpan> declSpans;
    std::unordered_map<std::uint32_t, FrameSpan> initSpans;
    for (const auto& stmtPtr : program.body) {
        if (!stmtPtr) continue;
        if (stmtPtr->kind == NodeKind::ExportDeclaration) {
            return result;
        }
        // Class declarations fall through: they contribute no top-level
        // declarators, and the scan below frames their bodies.
        if (stmtPtr->kind != NodeKind::VariableDeclaration) continue;
        const auto& vd = static_cast<const VariableDeclaration&>(*stmtPtr);
        for (const auto& d : vd.declarations) {
            if (!d || !d->id) return result;
            ++result.topDeclarators;
            if (d->init) {
                if (!d->init->span.valid() || !d->init->span.file) {
                    return result;
                }
                initSpans[d->nodeId] = FrameSpan{d->init->span.file,
                                                 d->init->span.begin.offset,
                                                 d->init->span.end.offset};
            }
            if (d->id->kind != NodeKind::Identifier) {
                patternDecls.insert(d->nodeId);
                continue;
            }
            const auto& id = static_cast<const Identifier&>(*d->id);
            if (!id.span.valid() || !id.span.file) return result;
            // Both declaration-level ids map to the declarator: sema keys
            // `resolvedBindings` by one or the other depending on the
            // binding kind; collecting both can only over-approximate
            // references.
            bindingOf[d->nodeId] = d->nodeId;
            bindingOf[id.nodeId] = d->nodeId;
            identifierDecls.insert(d->nodeId);
            declSpans[d->nodeId] = FrameSpan{id.span.file,
                                             id.span.begin.offset,
                                             id.span.end.offset};
            topNames.insert(id.name);
            topWriteDecls[id.name].push_back(d->nodeId);
        }
    }
    ModuleFrameScan scan(sema, bindingOf, topNames, topWriteDecls);
    for (const auto& stmtPtr : program.body) {
        if (stmtPtr) scan.walk(*stmtPtr);
    }
    if (scan.bad()) return result;
    const auto inFrame = [&scan](const FrameSpan& span) {
        for (const FrameSpan& frame : scan.frames()) {
            if (spanContains(frame, span)) return true;
        }
        return false;
    };
    std::unordered_set<std::uint32_t> kept(patternDecls.begin(),
                                           patternDecls.end());
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>> edges;
    for (const BindingUse& use : scan.uses()) {
        if (inFrame(use.span)) {
            kept.insert(use.binding);
            continue;
        }
        const FrameSpan& declSpan = declSpans[use.binding];
        if (use.span.file != declSpan.file ||
            use.span.begin < declSpan.begin) {
            kept.insert(use.binding);
            continue;
        }
        for (const auto& [src, initSpan] : initSpans) {
            if (spanContains(initSpan, use.span)) {
                edges[src].insert(use.binding);
            }
        }
    }
    std::vector<std::uint32_t> worklist(kept.begin(), kept.end());
    while (!worklist.empty()) {
        const std::uint32_t current = worklist.back();
        worklist.pop_back();
        for (const std::uint32_t dep : edges[current]) {
            if (kept.insert(dep).second) worklist.push_back(dep);
        }
    }
    for (const std::uint32_t decl : identifierDecls) {
        if (kept.count(decl) == 0) result.demotable.insert(decl);
    }
    result.complete = true;
    return result;
}

}  // namespace

// --- Generator - construction, diagnostics and top-level orchestration -------

GeneratorState::GeneratorState(DiagnosticSink& sink, const SemaResult& sema,
                               const std::string& moduleName, bool lineMapping,
                               const CodegenOptions& options)
    : sink_(sink), sema_(sema), moduleName_(moduleName),
      namesp_(suggestNamespace(moduleName)), options_(options),
      lineMapping_(lineMapping) {}

Generator::Generator(DiagnosticSink& sink, const SemaResult& sema,
                     const std::string& moduleName, bool lineDirectives,
                     const CodegenOptions& options)
    : GeneratorState(sink, sema, moduleName, lineDirectives, options) {}

// A hard type error at a use site. The int64 fast-path attempt is discarded
// on any diagnostic and the ordinary pass reports in place.
void Generator::reportTypeError(const Node& node, const std::string& message) {
    if (intMode_) intMode_->failed = true;
    if (suppressDiagnostics_) return;
    sink_.error(diagcode::kTypeMismatch, node.span, message);
}

// A codegen-stage diagnostic with its own code: the construct the program used
// is a program error (a member outside a documented surface, a value no C++
// spelling can carry), so it gets its own code and the ordinary compile-error
// exit.
void Generator::reportCodegenError(const Node& node, const std::string& code,
                                    const std::string& message) {
    if (intMode_) intMode_->failed = true;
    if (suppressDiagnostics_) return;
    if (node.nodeId != 0) {
        if (!reported_.insert(node.nodeId).second) {
            return;
        }
    }
    sink_.error(code, node.span, message);
}

// A real compile error: the construct has no lowering, so the program must not
// compile (the CLI stops before the C++ step). Inside an int64 fast-path
// attempt nothing is reported.
void Generator::reportUnsupported(const Node& node, const char* code,
                                   const std::string& message) {
    if (intMode_) intMode_->failed = true;
    if (suppressDiagnostics_) return;
    if (node.nodeId != 0) {
        if (!reported_.insert(node.nodeId).second) {
            return;
        }
    }
    sink_.error(code, node.span, message);
}

GeneratedModule Generator::run(const Program& program) {
    // The program-wide override analysis (spec: virtual dispatch): a
    // single-unit program IS its whole program, so the set is built from the
    // one unit before any class is emitted. The whole-program path installs
    // its own set (emit/program.cpp).
    const std::unordered_set<std::string> virtualSet =
        detail::buildVirtualMethodSet({&program});
    virtualMethodSet_ = &virtualSet;
    // Map-order observability (#20): reset the registry, scan this (single)
    // unit, and install the proven-unobserved spellings before any classify
    // runs. Whole-program mode installs its own union in buildAssembly.
    detail::resetMapOrderRegistry();
    {
        std::unordered_set<std::string> observed =
            detail::scanMapOrderObservability(program, sema_);
        std::unordered_set<std::string> unobserved;
        for (const std::string& seen : detail::mapOrderSeenSpellings()) {
            if (observed.count(seen) == 0) unobserved.insert(seen);
        }
        detail::setMapOrderUnobservedSpellings(unobserved);
    }
    // The worker unit lowers only its default-export arrow (spec 13); the
    // entry unit's ordinary walk follows.
    if (options_.workerModule) {
        return runWorkerModule(program);
    }
    // D79: a scaled `createServer` opts the whole unit into per-loop module
    // state. Units without the option keep the exact pre-D79 lowering.
    scaleMode_ = sema_.networkScaleMode;
    std::string decls;   // function forward declarations
    std::string defs;    // function definitions
    std::string mainBody;
    std::string globals;
    runUnit(program, decls, defs, mainBody, globals);
    GeneratedModule module;
    module.header = buildHeader(decls, globals);
    module.source = buildSource(decls, defs, globals, mainBody);
    return module;
}

// One unit's emit walk, shared by the single-unit assembly above and the
// whole-program assembler (emit/program.cpp): collect the unit's declarations
// and shapes, lower its top-level statements into the three sections, then
// prepend the resolved enum/object/JSON declarations and select the family
// includes from the emitted spellings.
// Whether the module bindings must stay at namespace scope, and the entry-body
// int64 proof when they need not. Declared functions used to force globals
// sight-unseen; they now demote per binding when the scan proves no frame in
// the unit names that binding, no frame-0 use precedes it, and no kept
// global's initializer reaches it (demotableModuleBindings). In a mixed unit
// `moduleNeedsGlobals_` stays true - kept siblings remain namespace globals
// and the unit-wide consumers (the int64 proof, escape analysis) stay
// conservative - while `demotedModuleBindings_` carries exactly the
// declarators module_var emits as entry locals. Program/scale/worker mode
// and exports still force globals for the whole unit. Class declarations
// no longer force globals sight-unseen: they route through the same
// demotable scan, which frames each class (constructor/method/accessor/
// static-block bodies, field initializers, computed keys, decorators,
// heritage expression) so any binding a class body names stays global
// per binding, and an unmodelable class still fails the scan closed to
// the unit-wide force. A unit where
// every declarator demotes keeps the whole-unit use-before-declaration
// check below - unless the binding-accurate demotable scan completed, whose
// kept-seeding already covers use-before-declaration per binding (a frame-0
// use preceding its declaration keeps that binding) and whose recorded
// uses resolve by binding, not by name: the name-keyed check misreads a
// function parameter spelled like a later top-level declaration (the
// spectral-norm `A(i, j)` params against the top-level `let i`/`let j`) as
// a use before declaration and would clear a proven demotion set. The
// int64 proof below keeps its own per-binding name guards either way.
void Generator::decideModuleScope(const Program& program) {
    demotedModuleBindings_.clear();
    bool demotionProven = false;
    const bool forcedGlobals = programMode_ || scaleMode_ ||
                               !workerSites_.empty() || !options_.workers.empty();
    bool hasExport = false;
    bool hasClass = false;
    if (!forcedGlobals) {
        for (const auto& stmtPtr : program.body) {
            if (!stmtPtr) continue;
            if (stmtPtr->kind == NodeKind::ExportDeclaration) {
                hasExport = true;
                break;
            }
            if (stmtPtr->kind == NodeKind::ClassDeclaration) {
                hasClass = true;
            }
        }
    }
    if (forcedGlobals || hasExport) {
        moduleNeedsGlobals_ = true;
    } else if (functions_.empty() && !hasClass) {
        // The demote-all fast path is frame-free only with no declared
        // functions and no class: a class body is a frame the scan must
        // frame-check per binding, so class-bearing units take the scan
        // branch below even when `functions_` is empty.
        moduleNeedsGlobals_ = false;
        for (const auto& stmtPtr : program.body) {
            if (!stmtPtr ||
                stmtPtr->kind != NodeKind::VariableDeclaration) {
                continue;
            }
            const auto& vd =
                static_cast<const VariableDeclaration&>(*stmtPtr);
            for (const auto& d : vd.declarations) {
                if (d && d->id && d->id->kind == NodeKind::Identifier) {
                    demotedModuleBindings_.insert(d->nodeId);
                }
            }
        }
    } else {
        const DemotableBindings result =
            demotableModuleBindings(program, sema_);
        if (!result.complete) {
            moduleNeedsGlobals_ = true;
        } else {
            demotionProven = true;
            demotedModuleBindings_ = result.demotable;
            moduleNeedsGlobals_ =
                demotedModuleBindings_.size() != result.topDeclarators;
        }
    }
    if (!moduleNeedsGlobals_ && !demotionProven) {
        moduleNeedsGlobals_ = moduleUsesBeforeDecl(program);
        if (moduleNeedsGlobals_) demotedModuleBindings_.clear();
    }
    if (!moduleNeedsGlobals_) analyzeTopInt64(program);
}

void Generator::runUnit(const Program& program, std::string& decls,
                        std::string& defs, std::string& mainBody,
                        std::string& globals) {
    unitSourceFile_ = program.span.file;
    currentProgram_ = &program;
    collectNumericConstants(program);
    for (const auto& stmtPtr : program.body) {
        if (!stmtPtr) continue;
        collectDeclaredNames(*stmtPtr);
        if (stmtPtr->kind == NodeKind::ImportDeclaration) {
            const auto& imp = static_cast<const ImportDeclaration&>(*stmtPtr);
            if (imp.source == "std/console") {
                consoleImported_ = true;
            }
            if (imp.source == "std/concurrency") {
                // `SharedResource` constructor recognition keys on the
                // imported local names (exact or aliased) this unit binds.
                for (const auto& sp : imp.specifiers) {
                    if (sp && sp->imported == "SharedResource") {
                        sharedResourceCtorNames_.insert(
                            sp->local.empty() ? sp->imported : sp->local);
                    }
                }
            }
        }
    }

    // Usage-based reification (STDLIB docs §04): register the unit's interface
    // record shapes before the emit walk, so a later `JSON.parse<T>` can name T.
    collectJsonShapes(program);

    // The unit's enums (spec 04): resolved before the emit walk (emit/enum.cpp).
    collectEnums(program);

    // The native bindings this unit imports (`import native "id" as alias`):
    // the alias map and the headers the generated .cpp must include.
    collectNativeImports(program);

    // Array element reads that can bind a const reference (array_refs.cpp).
    analyzeArrayRefs(program);

    // Private byte-valued arrays (narrow_arrays.cpp): runs after
    // `collectNumericConstants` above, which feeds its value proof.
    analyzeNarrowU8Arrays(program);

    // The worker sites (spec 13, D80): file sites arrive resolved from the CLI;
    // the inline form is synthesized into the same site model (worker.cpp).
    collectWorkerSites(program);

    // Module bindings become `main` locals only when this entry function is
    // their sole possible reader: a declared function, class, export or
    // worker that names them (decideModuleScope proves per unit whether any
    // frame does), or a reference that precedes the declaration (namespace
    // scope hoists, a local does not).
    // The entry-body int64 proof (support/top_int64.cpp) requires this
    // lowering, so it runs only after the condition is settled.
    decideModuleScope(program);

    // Counted-loop condition proofs (support/int/loop_proof): collect the
    // unit's ref/parameter declaration ids once, then raise the gate the
    // emitWhile/emitFor scans check. Until this runs the scan stays silent
    // and every checked add/sub is kept (fail-closed).
    refParamBindings_ = detail::collectRefParamBindings(program);
    paramBindings_ = detail::collectParamBindings(program);
    refParamBindingsPopulated_ = true;

    // The closure-capture analysis (spec 10): classify every function frame's
    // locals before the emit walk, so a shared mutable binding lowers to a
    // `Cell<T>` from its first declaration on.
    captures_ = analyzeCaptures(program);
    currentFrameId_ = program.nodeId;

    // The spec 15 object surface: rebuild the class/interface/object models
    // for this unit before anything is emitted, so a class used above its
    // declaration (and a function taking one) already has a C++ spelling.
    // In whole-program mode the model registry is shared across units (each
    // class carries its own namespace); resetting here would erase classes
    // imported from earlier units and break their lowering, so skip the
    // reset when every unit is walked in the same program build.
    if (!programMode_) {
        detail::ModelRegistry::get().reset();
    }
    detail::ModelRegistry::get().setNamespace(namesp_);
    std::unordered_map<std::string, std::string> classImports;
    for (const auto& [name, linked] : linkedNames_) {
        if (linked.classDecl == nullptr) continue;
        classImports[name] = linked.classCpp;
        classImports.try_emplace(linked.classDecl->name, linked.classCpp);
    }
    detail::ModelRegistry::get().setClassImports(std::move(classImports));
    collectModels(program);
    analyzeEscapeAllocations(program);
    // DP rolling-rows plans (#30): after escape analysis (its
    // narrow/stack-value decl sets are exclusion inputs) and after
    // collectNumericConstants/captures above. Fills rollingPlans_.
    analyzeRollingRows(program);
    analyzeDataViewLoops(program);

    emitTopLevelStatements(program, decls, defs, mainBody);

    if (scaleMode_) {
        // D79: replay the module-scope runtime initializers on every child loop
        // thread (the main thread already ran them in `mainBody` in source
        // order). The runtime calls this after the loop is created and before
        // the loop's uWS App exists.
        std::string hook = "\nvoid cp3_init_module_state() {\n";
        for (const std::string& initLine : moduleInitLines_) {
            hook += "    " + initLine + "\n";
        }
        hook += "}\n";
        defs += hook;
    }

    // The inline worker entries (D80) are ordinary functions of this unit: one
    // `cp3_inline_worker_<n>` per inline site, emitted after the unit's own
    // declarations so their bodies can call this unit's top-level functions.
    emitInlineWorkerEntries(decls, defs);

    // Class structs materialize after the walk (every class and signature is
    // registered by then), before the structural object/interface structs (a
    // method signature can still register a new object shape while it emits).
    emitAllClasses();
    if (workerProgramModule_) mainBody = workerStaticBlockInits_ + mainBody;
    objectDecls_ = objectStructsText();
    if (!objectDecls_.empty()) needsRef_ = true;

    // Enums first (signatures and record shapes can name one), then the JSON
    // record structs, the structs reifying generic-call object literals
    // (support/generic.cpp), class forward declarations and structs, the
    // structural object value shapes, and then the unit's own declarations.
    // All are namespace-scope and complete before any builder reads them.
    decls = enumDecls_ + classFwdDecls_ + jsonShapeDecls_ + objectDecls_ +
            genericDecls_ + classDecls_ + decls;
    defs = classDefs_ + defs;
    const std::string iface = interfaceGlobalText();
    globals = forwardDeclareGlobals(iface + decls + defs + mainBody) +
              objectGlobalDeclsFor(iface + decls + defs + mainBody, needsWorker_) +
              iface;

    // A tuple can surface only in a signature (a tuple return type or a tuple
    // parameter) with no literal or index read to raise the flag; scan the
    // emitted spellings before the header chooses its includes.
    const std::string unitText = decls + defs + mainBody;
    if (unitText.find("std::tuple") != std::string::npos ||
        unitText.find("std::make_tuple") != std::string::npos ||
        unitText.find("std::get<") != std::string::npos) {
        needsTuple_ = true;
    }

    // The family include (D69) follows the emitted spellings
    // (support/usage_includes.cpp).
    applyUsageIncludes(decls + defs + globals + mainBody);
}

namespace {

std::optional<double> evalNumericConstant(
    const Expr& expression,
    const std::unordered_map<std::string, double>& values) {
    switch (expression.kind) {
        case NodeKind::NumberLiteral:
            return static_cast<const NumberLiteral&>(expression).value;
        case NodeKind::Identifier: {
            const std::string& name =
                static_cast<const Identifier&>(expression).name;
            const auto found = values.find(name);
            return found == values.end() ? std::nullopt
                                         : std::optional<double>(found->second);
        }
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(expression);
            if (!unary.operand || (unary.op != UnaryOp::Negate &&
                                   unary.op != UnaryOp::Plus)) {
                return std::nullopt;
            }
            const auto operand = evalNumericConstant(*unary.operand, values);
            if (!operand) return std::nullopt;
            const double result = unary.op == UnaryOp::Negate ? -*operand
                                                              : *operand;
            return std::isfinite(result) ? std::optional<double>(result)
                                         : std::nullopt;
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(expression);
            if (!binary.left || !binary.right) return std::nullopt;
            const auto left = evalNumericConstant(*binary.left, values);
            const auto right = evalNumericConstant(*binary.right, values);
            if (!left || !right) return std::nullopt;
            double result = 0.0;
            switch (binary.op) {
                case BinaryOp::Add: result = *left + *right; break;
                case BinaryOp::Subtract: result = *left - *right; break;
                case BinaryOp::Multiply: result = *left * *right; break;
                case BinaryOp::Divide:
                    if (*right == 0.0) return std::nullopt;
                    result = *left / *right;
                    break;
                default: return std::nullopt;
            }
            return std::isfinite(result) ? std::optional<double>(result)
                                         : std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

}  // namespace

void Generator::collectNumericConstants(const Program& program) {
    numericConstBindings_.clear();
    constStringLiterals_.clear();
    asciiStringBindings_.clear();
    std::unordered_map<std::string, double> values;
    std::unordered_map<std::string, std::string> stringValues;
    for (const StmtPtr& statement : program.body) {
        if (!statement || statement->kind != NodeKind::VariableDeclaration) {
            continue;
        }
        const auto& declaration =
            static_cast<const VariableDeclaration&>(*statement);
        if (declaration.kind != VarKind::Const) continue;
        for (const VariableDeclaratorPtr& item : declaration.declarations) {
            if (!item || !item->id || item->id->kind != NodeKind::Identifier ||
                !item->init) {
                continue;
            }
            const std::string& name =
                static_cast<const Identifier&>(*item->id).name;
            if (isKnownAsciiString(*item->init)) {
                asciiStringBindings_.insert(item->nodeId);
            }
            // ASCII string literals (and consts chained from them) feed
            // the append(charAt(...)) byte transform: byte index equals
            // code-point index only when every byte is ASCII.
            {
                const Expr* lit = item->init.get();
                std::string litValue;
                bool isLit = false;
                if (lit->kind == NodeKind::StringLiteral) {
                    litValue =
                        static_cast<const StringLiteral&>(*lit).value;
                    isLit = true;
                } else if (lit->kind == NodeKind::Identifier) {
                    const auto it = stringValues.find(
                        static_cast<const Identifier&>(*lit).name);
                    if (it != stringValues.end()) {
                        litValue = it->second;
                        isLit = true;
                    }
                }
                if (isLit) {
                    bool ascii = true;
                    for (const unsigned char ch : litValue) {
                        if (ch >= 0x80) ascii = false;
                    }
                    if (ascii) {
                        stringValues[name] = litValue;
                        constStringLiterals_[item->nodeId] = litValue;
                        continue;
                    }
                }
            }
            const auto value = evalNumericConstant(*item->init, values);
            if (!value) continue;
            values[name] = *value;
            numericConstBindings_[item->nodeId] = *value;
        }
    }
}


// --- CodeGenerator (frozen boundary) ------------------------------------------

GeneratedModule CodeGenerator::generate(const Program& program,
                                        const SemaResult& sema,
                                        const std::string& moduleName) {
    return generate(program, sema, moduleName, CodegenOptions{});
}

GeneratedModule CodeGenerator::generate(const Program& program,
                                        const SemaResult& sema,
                                        const std::string& moduleName,
                                        const CodegenOptions& options) {
    Generator generator(sink_, sema, moduleName, lineDirectives_, options);
    return generator.run(program);
}

GeneratedModule CodeGenerator::generate(const Program& program,
                                        const std::string& moduleName) {
    return generate(program, SemaResult{}, moduleName);
}

}  // namespace cp3
