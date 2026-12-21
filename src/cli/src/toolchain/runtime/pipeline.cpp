// =============================================================================
// src/cli/src/toolchain/pipeline.cpp - wiring the frozen frontend stages together.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/pipeline.hpp.
//
// Stages communicate only through the frozen boundaries:
//   SourceManager -> ModuleLoader -> SemanticAnalyzer -> CodeGenerator
// and every stage reports through a DiagnosticSink; the CLI renders. The
// module loader owns ��18 prelude injection and import resolution; sema's
// nodeId-keyed side tables (SemaResult) are threaded into the three-argument
// generator (DECISIONS D1/D14) - this file is the single change site.
// =============================================================================
#include "detail/toolchain/pipeline.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/core/ast.hpp"
#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"
#include "cp3/modules.hpp"
#include "cp3/sema.hpp"

#include "detail/toolchain/interface_hash.hpp"

#include "detail/pkg/json.hpp"
#include "detail/pkg/lockfile.hpp"
#include "detail/pkg/package_graph.hpp"
#include "detail/native/native_project.hpp"
#include "detail/pkg/package_json.hpp"

namespace cp3::cli {

namespace {

// One unit's exported surface, in the shape sema's import table consumes.
struct ExportSurface {
    ImportedBindings named;
    bool hasDefault = false;
    ImportedBinding defaultExport;
};

using ExportSurfaceMap = std::unordered_map<std::uint32_t, ExportSurface>;

struct DependencyKey {
    std::uint32_t importer = 0;
    const SourceFile* file = nullptr;
    std::uint32_t offset = 0;

    bool operator<(const DependencyKey& other) const {
        if (importer != other.importer) return importer < other.importer;
        if (file != other.file) return file < other.file;
        return offset < other.offset;
    }
};

std::map<DependencyKey, const ModuleDependency*> dependencyIndex(
    const ModuleGraph& graph) {
    std::map<DependencyKey, const ModuleDependency*> out;
    for (const ModuleDependency& dep : graph.dependencies()) {
        out[DependencyKey{dep.importer, dep.span.file, dep.span.begin.offset}] =
            &dep;
    }
    return out;
}

const ModuleDependency* dependencyOf(
    const ModuleGraph& graph, std::uint32_t importer, const SourceSpan& span,
    const std::map<DependencyKey, const ModuleDependency*>& index) {
    const auto it =
        index.find(DependencyKey{importer, span.file, span.begin.offset});
    (void)graph;
    return it == index.end() ? nullptr : it->second;
}

const FunctionInfo* functionInfoOf(const SemaResult& sema,
                                   std::uint32_t declNodeId) {
    const auto it = sema.functions.find(declNodeId);
    return it == sema.functions.end() ? nullptr : &it->second;
}

ImportedBinding functionBinding(const SemaResult& sema,
                                const FunctionDeclaration& fn) {
    ImportedBinding out;
    out.isValue = true;
    out.isFunction = true;
    if (const FunctionInfo* fi = functionInfoOf(sema, fn.nodeId)) {
        out.type = Type::function(fi->paramTypes, fi->returnType);
        out.typeParams = fi->typeParams;
        out.paramTypes = fi->paramTypes;
        out.paramOptional = fi->paramOptional;
        out.hasRest = fi->hasRest;
        out.returnType = fi->returnType;
    } else {
        out.type = Type::function({}, Type::unknown());
        out.returnType = Type::unknown();
    }
    out.isAsync = fn.isAsync;
    return out;
}

ImportedBinding valueBinding(const Type& type, bool isType = false,
                             bool isValue = true) {
    ImportedBinding out;
    out.type = type;
    out.isType = isType;
    out.isValue = isValue;
    return out;
}

// The symbol a top-level declaration binds under `name`, if sema published one.
const SymbolInfo* symbolNamed(const SemaResult& sema, const std::string& name) {
    for (const auto& entry : sema.symbols) {
        if (entry.second.name == name) return &entry.second;
    }
    return nullptr;
}

// A type-only declaration (interface / type alias) is importable in a type
// position but has no value at runtime.
bool isTypeOnlyDeclaration(const Stmt& decl) {
    return decl.kind == NodeKind::InterfaceDeclaration ||
           decl.kind == NodeKind::TypeAliasDeclaration;
}

std::string declarationName(const Stmt& decl) {
    switch (decl.kind) {
        case NodeKind::FunctionDeclaration:
            return static_cast<const FunctionDeclaration&>(decl).name;
        case NodeKind::ClassDeclaration:
            return static_cast<const ClassDeclaration&>(decl).name;
        case NodeKind::InterfaceDeclaration:
            return static_cast<const InterfaceDeclaration&>(decl).name;
        case NodeKind::EnumDeclaration:
            return static_cast<const EnumDeclaration&>(decl).name;
        case NodeKind::TypeAliasDeclaration:
            return static_cast<const TypeAliasDeclaration&>(decl).name;
        default:
            return {};
    }
}

// Adds one declaration's exported bindings. Variables contribute one binding
// per declarator name; a destructuring pattern contributes each identifier it
// introduces (the sema symbol table already has one entry per name).
void addDeclarationExports(const Stmt& decl, const SemaResult& sema,
                           ExportSurface& out) {
    switch (decl.kind) {
        case NodeKind::FunctionDeclaration: {
            const auto& fn = static_cast<const FunctionDeclaration&>(decl);
            if (!fn.name.empty()) out.named[fn.name] = functionBinding(sema, fn);
            return;
        }
        case NodeKind::ClassDeclaration: {
            const auto& c = static_cast<const ClassDeclaration&>(decl);
            if (c.name.empty()) return;
            ImportedBinding b;
            b.type = Type::named(TypeKind::Class, c.name);
            b.isValue = true;
            b.isType = true;
            b.classDecl = &c;
            b.classOwnerSema = &sema;
            if (const SymbolInfo* si = symbolNamed(sema, c.name)) b.type = si->type;
            out.named[c.name] = std::move(b);
            return;
        }
        case NodeKind::EnumDeclaration: {
            const auto& e = static_cast<const EnumDeclaration&>(decl);
            if (e.name.empty()) return;
            ImportedBinding b;
            b.type = Type::named(TypeKind::Enum, e.name);
            b.isValue = true;
            b.isType = true;
            if (const SymbolInfo* si = symbolNamed(sema, e.name)) b.type = si->type;
            out.named[e.name] = std::move(b);
            return;
        }
        case NodeKind::InterfaceDeclaration:
        case NodeKind::TypeAliasDeclaration: {
            const std::string name = declarationName(decl);
            if (name.empty()) return;
            ImportedBinding b;
            b.type = Type::unknown();
            b.isValue = false;
            b.isType = true;
            if (decl.kind == NodeKind::InterfaceDeclaration) {
                b.interfaceDecl = static_cast<const InterfaceDeclaration*>(&decl);
            } else {
                b.aliasDecl = static_cast<const TypeAliasDeclaration*>(&decl);
            }
            out.named[name] = std::move(b);
            return;
        }
        case NodeKind::VariableDeclaration: {
            const auto& vd = static_cast<const VariableDeclaration&>(decl);
            for (const VariableDeclaratorPtr& d : vd.declarations) {
                if (!d) continue;
                const SymbolInfo* si = nullptr;
                if (const auto it = sema.symbols.find(d->nodeId);
                    it != sema.symbols.end()) {
                    si = &it->second;
                }
                if (si == nullptr && d->id &&
                    d->id->kind == NodeKind::Identifier) {
                    si = symbolNamed(
                        sema, static_cast<const Identifier&>(*d->id).name);
                }
                if (si == nullptr) continue;
                out.named[si->name] = valueBinding(si->type);
            }
            return;
        }
        default:
            return;
    }
}

bool constantTypeDeclaration(const Stmt& stmt, const std::string& name);

// The declaration that binds `name` in a unit, if it has one. Class/interface/
// alias declarations do not publish a top-level symbol the way functions and
// variables do, so the codegen and the trailing `export { }` form need this
// to funnel the declaration's AST node into the binding.
const Stmt* topLevelDeclaration(const CompilationUnit& unit,
                                const std::string& name) {
    if (!unit.ast) return nullptr;
    for (const StmtPtr& stmt : unit.ast->body) {
        if (!stmt) continue;
        const std::string declName = declarationName(*stmt);
        if (!declName.empty() && declName == name) return stmt.get();
    }
    return nullptr;
}

// The binding of a local name, for `export { local as exported }`.
std::optional<ImportedBinding> localBinding(const CompilationUnit& unit,
                                            const SemaResult& sema,
                                            const std::string& name) {
    if (const SymbolInfo* si = symbolNamed(sema, name)) {
        ImportedBinding b;
        b.type = si->type;
        b.isValue = true;
        b.isFunction = si->isFunction;
        if (si->isFunction) {
            if (const FunctionInfo* fi = functionInfoOf(sema, si->declNodeId)) {
                b.type = Type::function(fi->paramTypes, fi->returnType);
                b.typeParams = fi->typeParams;
                b.paramTypes = fi->paramTypes;
                b.paramOptional = fi->paramOptional;
                b.hasRest = fi->hasRest;
                b.returnType = fi->returnType;
            }
        }
        if (si->type.kind == TypeKind::Class) {
            b.isType = true;
            // The trailing `export { Frame }` form carries no declaration
            // pointer the way inline exports do; find the class node so
            // dependent code can type-check/reject members of the exported
            // class the same way.
            if (const Stmt* decl = topLevelDeclaration(unit, name);
                decl != nullptr && decl->kind == NodeKind::ClassDeclaration) {
                b.classDecl = static_cast<const ClassDeclaration*>(decl);
                b.classOwnerSema = &sema;
            }
        }
        if (si->type.kind == TypeKind::Enum) b.isType = true;
        return b;
    }
    if (!unit.ast) return std::nullopt;
    for (const StmtPtr& stmt : unit.ast->body) {
        if (!stmt) continue;
        if (constantTypeDeclaration(*stmt, name)) {
            ImportedBinding b;
            b.type = Type::unknown();
            b.isType = true;
            b.isValue = false;
            if (stmt->kind == NodeKind::InterfaceDeclaration) {
                b.interfaceDecl =
                    static_cast<const InterfaceDeclaration*>(stmt.get());
            } else if (stmt->kind == NodeKind::TypeAliasDeclaration) {
                b.aliasDecl =
                    static_cast<const TypeAliasDeclaration*>(stmt.get());
            }
            return b;
        }
    }
    return std::nullopt;
}

bool constantTypeDeclaration(const Stmt& stmt, const std::string& name) {
    return isTypeOnlyDeclaration(stmt) && declarationName(stmt) == name;
}

// =============================================================================
// Same-module linking
// =============================================================================
// An imported declaration's annotations can name other top-level declarations
// of the module that defines it (`type LaterAlias = Later`, `class Client {
// connect(o: Opts) }`). Those names are not this unit's imports, but the
// defining module resolved them when it was analyzed, and the consumer TU
// re-resolves the imported declaration bodies against its own type table - so
// the siblings must be re-registered there too. Linking below computes the
// transitive closure from the already-imported declarations to the defining
// module's own exported declarations, so the re-registration can find them.
// Linked entries only ever feed the type table and the class/interface/alias
// registries; they never declare a binding in this unit's value scope.

void collectFreeTypeNames(const TypeNode* t,
                          const std::unordered_set<std::string>& bound,
                          std::unordered_set<std::string>& out);
void collectFreeTypeParamNames(const TypeParamList& tps,
                               const std::unordered_set<std::string>& bound,
                               std::unordered_set<std::string>& out);

void collectFreeSignatureNames(const SignatureMember& m,
                               const std::unordered_set<std::string>& bound,
                               std::unordered_set<std::string>& out) {
    switch (m.kind) {
        case NodeKind::PropertySignature:
            collectFreeTypeNames(static_cast<const PropertySignature&>(m).type.get(),
                                 bound, out);
            return;
        case NodeKind::MethodSignature: {
            const auto& ms = static_cast<const MethodSignature&>(m);
            auto fnBound = bound;
            for (const auto& tp : ms.typeParams)
                if (tp) fnBound.insert(tp->name);
            collectFreeTypeParamNames(ms.typeParams, fnBound, out);
            for (const ParameterPtr& p : ms.params)
                if (p && p->type) collectFreeTypeNames(p->type.get(), fnBound, out);
            collectFreeTypeNames(ms.returnType.get(), fnBound, out);
            return;
        }
        case NodeKind::IndexSignature: {
            const auto& is = static_cast<const IndexSignature&>(m);
            collectFreeTypeNames(is.keyType.get(), bound, out);
            collectFreeTypeNames(is.valueType.get(), bound, out);
            return;
        }
        default:
            return;
    }
}

void collectFreeTypeParamNames(const TypeParamList& tps,
                               const std::unordered_set<std::string>& bound,
                               std::unordered_set<std::string>& out) {
    for (const TypeParameterPtr& tp : tps) {
        if (!tp) continue;
        collectFreeTypeNames(tp->constraint.get(), bound, out);
        collectFreeTypeNames(tp->defaultType.get(), bound, out);
    }
}

void collectFreeTypeNames(const TypeNode* t,
                          const std::unordered_set<std::string>& bound,
                          std::unordered_set<std::string>& out) {
    if (t == nullptr) return;
    switch (t->kind) {
        case NodeKind::NamedType: {
            const auto& nt = static_cast<const NamedType&>(*t);
            if (!nt.name.empty() && bound.find(nt.name) == bound.end()) out.insert(nt.name);
            for (const TypePtr& a : nt.typeArgs) collectFreeTypeNames(a.get(), bound, out);
            return;
        }
        case NodeKind::UnionType:
            for (const TypePtr& m : static_cast<const UnionType&>(*t).types)
                collectFreeTypeNames(m.get(), bound, out);
            return;
        case NodeKind::ArrayType:
            collectFreeTypeNames(static_cast<const ArrayType&>(*t).element.get(), bound, out);
            return;
        case NodeKind::TupleType:
            for (const TypePtr& e : static_cast<const TupleType&>(*t).elements)
                collectFreeTypeNames(e.get(), bound, out);
            return;
        case NodeKind::FunctionType: {
            const auto& ft = static_cast<const FunctionType&>(*t);
            auto fnBound = bound;
            for (const auto& tp : ft.typeParams)
                if (tp) fnBound.insert(tp->name);
            collectFreeTypeParamNames(ft.typeParams, fnBound, out);
            for (const ParameterPtr& p : ft.params)
                if (p && p->type) collectFreeTypeNames(p->type.get(), fnBound, out);
            collectFreeTypeNames(ft.returnType.get(), fnBound, out);
            return;
        }
        case NodeKind::ObjectType:
            for (const SignatureMemberPtr& m : static_cast<const ObjectType&>(*t).members)
                if (m) collectFreeSignatureNames(*m, bound, out);
            return;
        case NodeKind::ParenthesizedType:
            collectFreeTypeNames(static_cast<const ParenthesizedType&>(*t).inner.get(),
                                 bound, out);
            return;
        default:
            // LiteralType and PrefixedType carry no names.
            return;
    }
}

std::unordered_set<std::string> ownTypeParamNames(const TypeParamList& tps) {
    std::unordered_set<std::string> out;
    for (const TypeParameterPtr& tp : tps)
        if (tp) out.insert(tp->name);
    return out;
}

// The names of other top-level declarations one declaration's annotations
// reference (a best-effort syntactic scan of the annotation grammar; names
// bound by the declaration's own type parameters are excluded).
std::unordered_set<std::string> freeTypeNamesOf(const Stmt& decl) {
    std::unordered_set<std::string> out;
    switch (decl.kind) {
        case NodeKind::ClassDeclaration: {
            const auto& c = static_cast<const ClassDeclaration&>(decl);
            const auto bound = ownTypeParamNames(c.typeParams);
            collectFreeTypeParamNames(c.typeParams, bound, out);
            collectFreeTypeNames(c.extendsType.get(), bound, out);
            for (const TypePtr& t : c.implementsTypes) collectFreeTypeNames(t.get(), bound, out);
            for (const ClassMemberPtr& mp : c.members) {
                if (!mp) continue;
                if (mp->kind == NodeKind::PropertyDeclaration) {
                    const auto& p = static_cast<const PropertyDeclaration&>(*mp);
                    collectFreeTypeNames(p.type.get(), bound, out);
                } else if (mp->kind == NodeKind::MethodDeclaration) {
                    const auto& md = static_cast<const MethodDeclaration&>(*mp);
                    auto fnBound = bound;
                    for (const auto& tp : md.typeParams)
                        if (tp) fnBound.insert(tp->name);
                    collectFreeTypeParamNames(md.typeParams, fnBound, out);
                    for (const ParameterPtr& p : md.params)
                        if (p && p->type) collectFreeTypeNames(p->type.get(), fnBound, out);
                    collectFreeTypeNames(md.returnType.get(), fnBound, out);
                } else if (mp->kind == NodeKind::AccessorDeclaration) {
                    const auto& a = static_cast<const AccessorDeclaration&>(*mp);
                    for (const ParameterPtr& p : a.params)
                        if (p && p->type) collectFreeTypeNames(p->type.get(), bound, out);
                    collectFreeTypeNames(a.returnType.get(), bound, out);
                } else if (mp->kind == NodeKind::ConstructorDeclaration) {
                    const auto& cd = static_cast<const ConstructorDeclaration&>(*mp);
                    for (const ParameterPtr& p : cd.params)
                        if (p && p->type) collectFreeTypeNames(p->type.get(), bound, out);
                }
            }
            return out;
        }
        case NodeKind::InterfaceDeclaration: {
            const auto& i = static_cast<const InterfaceDeclaration&>(decl);
            const auto bound = ownTypeParamNames(i.typeParams);
            collectFreeTypeParamNames(i.typeParams, bound, out);
            for (const TypePtr& e : i.extendsTypes) collectFreeTypeNames(e.get(), bound, out);
            for (const SignatureMemberPtr& m : i.members)
                if (m) collectFreeSignatureNames(*m, bound, out);
            return out;
        }
        case NodeKind::TypeAliasDeclaration: {
            const auto& t = static_cast<const TypeAliasDeclaration&>(decl);
            const auto bound = ownTypeParamNames(t.typeParams);
            collectFreeTypeParamNames(t.typeParams, bound, out);
            collectFreeTypeNames(t.type.get(), bound, out);
            return out;
        }
        default:
            return out;
    }
}

// The declaration one import binding carries, if any.
const Stmt* declarationStmt(const ImportedBinding& binding) {
    if (binding.classDecl != nullptr)
        return static_cast<const Stmt*>(binding.classDecl);
    if (binding.interfaceDecl != nullptr)
        return static_cast<const Stmt*>(binding.interfaceDecl);
    if (binding.aliasDecl != nullptr)
        return static_cast<const Stmt*>(binding.aliasDecl);
    return nullptr;
}

// Finds `name` in one module's exported surface: the named export, or a
// default export whose declaration is that declaration.
std::optional<ImportedBinding> linkedBinding(const ExportSurface& surface,
                                             const std::string& name) {
    if (const auto found = surface.named.find(name);
        found != surface.named.end()) {
        return found->second;
    }
    if (surface.hasDefault) {
        const ImportedBinding& d = surface.defaultExport;
        if (const Stmt* decl = declarationStmt(d);
            decl != nullptr && declarationName(*decl) == name) {
            return d;
        }
    }
    return std::nullopt;
}

void collectClassTypeNames(const Type& type, std::unordered_set<std::string>& names) {
    if (type.kind == TypeKind::Class) names.insert(type.name);
    for (const auto& part : type.parts) collectClassTypeNames(part, names);
}

const SemaResult* semaForUnit(
    const CompilationUnit& unit, const SemaResult& entrySema,
    const std::unordered_map<std::uint32_t, SemaResult>& unitSemas) {
    if (unit.isEntry) return &entrySema;
    const auto it = unitSemas.find(unit.id);
    return it == unitSemas.end() ? nullptr : &it->second;
}

class ExportCollector {
public:
    ExportCollector(const ModuleGraph& graph, const SemaResult& entrySema,
                    const std::unordered_map<std::uint32_t, SemaResult>& unitSemas)
        : graph_(graph),
          entrySema_(entrySema),
          unitSemas_(unitSemas),
          deps_(dependencyIndex(graph)) {}

    const ExportSurface& surfaceOf(CompilationUnit& unit) {
        const auto cached = surfaces_.find(unit.id);
        if (cached != surfaces_.end()) return cached->second;
        // A cycle contributes the partial surface; the cache entry exists
        // before recursion, exactly like the codegen link builder.
        ExportSurface& surface = surfaces_[unit.id];
        if (visiting_.count(unit.id) != 0 || !unit.ast) return surface;
        const SemaResult* sema = semaForUnit(unit, entrySema_, unitSemas_);
        if (sema == nullptr) return surface;
        visiting_.insert(unit.id);
        for (const StmtPtr& stmt : unit.ast->body) {
            if (!stmt || stmt->kind != NodeKind::ExportDeclaration) continue;
            applyExport(static_cast<const ExportDeclaration&>(*stmt), unit,
                        *sema, surface);
        }
        visiting_.erase(unit.id);
        return surface;
    }

    // Links the same-module declarations an imported binding's annotations
    // transitively reference into `out` (type positions only) - see the
    // "Same-module linking" block above. `homes` maps each binding to the
    // exported surface of the module it came from.
    void linkSameModuleTypes(ImportedBindings& out,
                             std::unordered_map<std::string,
                                                const ExportSurface*>& homes) {
        struct Item {
            const Stmt* decl;
            const ExportSurface* surface;
        };
        std::vector<Item> work;
        std::unordered_set<const Stmt*> seenDecls;
        const auto linkType = [&](const std::string& name, const ExportSurface* surface) {
            if (out.contains(name)) return;
            const auto linked = linkedBinding(*surface, name);
            if (!linked || !linked->isType) return;
            out.emplace(name, *linked);
            homes[name] = surface;
            if (const Stmt* decl = declarationStmt(*linked); decl && seenDecls.insert(decl).second) {
                work.push_back({decl, surface});
            }
        };
        // A factory or exported value can expose a class even when the
        // consumer imports only that value. Register its member signatures
        // before checking calls on the inferred instance type.
        std::vector<std::pair<std::string, const ExportSurface*>> exposedClasses;
        for (const auto& [name, binding] : out) {
            const auto home = homes.find(name);
            if (home == homes.end()) continue;
            const Stmt* decl = declarationStmt(binding);
            if (decl && seenDecls.insert(decl).second) {
                work.push_back({decl, home->second});
            }
            if (!binding.isValue || binding.isType) continue;
            std::unordered_set<std::string> names;
            collectClassTypeNames(binding.type, names);
            for (const auto& className : names) exposedClasses.emplace_back(className, home->second);
        }
        for (const auto& [name, surface] : exposedClasses) linkType(name, surface);
        while (!work.empty()) {
            const Item item = work.back();
            work.pop_back();
            for (const std::string& name : freeTypeNamesOf(*item.decl)) {
                linkType(name, item.surface);
            }
        }
    }

    // Builds the import table sema needs for one unit: local binding name ->
    // the exported declaration's type/signature.
    ImportedBindings importsFor(CompilationUnit& unit) {
        ImportedBindings out;
        if (!unit.ast) return out;
        std::unordered_map<std::string, const ExportSurface*> homes;
        const auto add = [&](const std::string& name, ImportedBinding binding,
                             const ExportSurface& home) {
            out[name] = std::move(binding);
            homes[name] = &home;
        };
        for (const StmtPtr& stmt : unit.ast->body) {
            if (!stmt || stmt->kind != NodeKind::ImportDeclaration) continue;
            const auto& imp = static_cast<const ImportDeclaration&>(*stmt);
            const ModuleDependency* dep =
                dependencyOf(graph_, unit.id, imp.span, deps_);
            const bool moduleTarget =
                dep != nullptr &&
                (dep->resolution == ModuleResolution::Local ||
                 dep->resolution == ModuleResolution::Package);
            if (!moduleTarget || dep->imported == UINT32_MAX) continue;
            CompilationUnit* target = graph_.unit(dep->imported);
            if (target == nullptr) continue;
            const ExportSurface& targetSurface = surfaceOf(*target);
            if (!imp.defaultBinding.empty() && targetSurface.hasDefault) {
                add(imp.defaultBinding, targetSurface.defaultExport, targetSurface);
            }
            for (const ImportSpecifierPtr& spec : imp.specifiers) {
                if (!spec) continue;
                const auto found = targetSurface.named.find(spec->imported);
                if (found == targetSurface.named.end()) continue;
                const std::string local =
                    spec->local.empty() ? spec->imported : spec->local;
                add(local, found->second, targetSurface);
            }
        }
        linkSameModuleTypes(out, homes);
        // Type names in an exported function or value are spelled in the
        // declaring module. When two package instances export the same class,
        // translate those names through the importing unit's own aliases.
        std::unordered_map<const ExportSurface*, std::map<std::string, std::string>> classAliases;
        for (const auto& [name, binding] : out) {
            if (!binding.classDecl) continue;
            auto& aliases = classAliases[homes.at(name)];
            const auto& original = binding.classDecl->name;
            const auto found = aliases.find(original);
            if (found == aliases.end() || name == original ||
                (found->second != original && name < found->second)) aliases[original] = name;
        }
        for (auto& [name, binding] : out) {
            const auto aliases = classAliases.find(homes.at(name));
            if (aliases == classAliases.end()) continue;
            const auto remap = [&](auto&& self, Type& type) -> void {
                if (type.kind == TypeKind::Class) {
                    if (const auto local = aliases->second.find(type.name); local != aliases->second.end())
                        type.name = local->second;
                }
                for (auto& part : type.parts) self(self, part);
            };
            remap(remap, binding.type);
            remap(remap, binding.returnType);
            for (auto& type : binding.paramTypes) remap(remap, type);
            for (auto& type : binding.typeParams) remap(remap, type);
        }
        return out;
    }

private:
    CompilationUnit* targetOf(const ExportDeclaration& ed,
                              const CompilationUnit& unit) const {
        const ModuleDependency* dep =
            dependencyOf(graph_, unit.id, ed.span, deps_);
        const bool moduleTarget =
            dep != nullptr &&
            (dep->resolution == ModuleResolution::Local ||
             dep->resolution == ModuleResolution::Package);
        if (!moduleTarget || dep->imported == UINT32_MAX) return nullptr;
        return graph_.unit(dep->imported);
    }

    void applyExport(const ExportDeclaration& ed, CompilationUnit& unit,
                     const SemaResult& sema, ExportSurface& out) {
        const auto lookupLocal = [&](const std::string& name) {
            const auto imports = importsFor(unit);
            const auto found = imports.find(name);
            if (found != imports.end()) return std::optional<ImportedBinding>(found->second);
            auto binding = localBinding(unit, sema, name);
            return binding;
        };
        switch (ed.kind) {
            case ExportKind::Declaration: {
                ExportSurface declared;
                if (ed.declaration) addDeclarationExports(*ed.declaration, sema, declared);
                for (auto& [name, binding] : declared.named) {
                    out.named[name] = std::move(binding);
                }
                return;
            }
            case ExportKind::Named:
                for (const ExportSpecifierPtr& spec : ed.specifiers) {
                    if (!spec) continue;
                    const auto binding = lookupLocal(spec->local);
                    if (!binding) continue;
                    const std::string exported =
                        spec->exported.empty() ? spec->local : spec->exported;
                    out.named[exported] = *binding;
                }
                return;
            case ExportKind::Default: {
                out.hasDefault = true;
                if (ed.defaultExpr) {
                    ImportedBinding b;
                    if (const Type* t = sema.typeOf(ed.defaultExpr->nodeId)) {
                        b.type = *t;
                    }
                    if (ed.defaultExpr->kind == NodeKind::Identifier) {
                        const std::string name =
                            static_cast<const Identifier&>(*ed.defaultExpr).name;
                        if (const auto local = lookupLocal(name)) {
                            b = *local;
                        }
                    }
                    b.isValue = true;
                    out.defaultExport = std::move(b);
                    return;
                }
                // `export default function show() {}` / `export default class
                // Frame {} / `export default interface Sized {}` / enums /
                // aliases: the declaration itself is the default. The
                // function's local binding resolves like `export default
                // show` would, so every cross-module resolver can find it.
                if (ed.declaration) {
                    const std::string name = declarationName(*ed.declaration);
                    if (!name.empty()) {
                        if (const auto binding =
                                lookupLocal(name)) {
                            out.defaultExport = *binding;
                        }
                    }
                }
                return;
            }
            case ExportKind::ReExportNamed: {
                CompilationUnit* target = targetOf(ed, unit);
                if (target == nullptr) return;
                const ExportSurface& targetSurface = surfaceOf(*target);
                for (const ExportSpecifierPtr& spec : ed.specifiers) {
                    if (!spec) continue;
                    const auto found = targetSurface.named.find(spec->local);
                    if (found == targetSurface.named.end()) continue;
                    const std::string exported =
                        spec->exported.empty() ? spec->local : spec->exported;
                    out.named[exported] = found->second;
                }
                return;
            }
            case ExportKind::ReExportAll: {
                CompilationUnit* target = targetOf(ed, unit);
                if (target == nullptr) return;
                const ExportSurface& targetSurface = surfaceOf(*target);
                for (const auto& entry : targetSurface.named) {
                    out.named[entry.first] = entry.second;
                }
                return;
            }
        }
    }

    const ModuleGraph& graph_;
    const SemaResult& entrySema_;
    const std::unordered_map<std::uint32_t, SemaResult>& unitSemas_;
    std::map<DependencyKey, const ModuleDependency*> deps_;
    ExportSurfaceMap surfaces_;
    std::unordered_set<std::uint32_t> visiting_;
};

// The units in dependency order, entry included. Preludes arrive through their
// importers and are never analyzed standalone.
std::vector<CompilationUnit*> analysisOrder(const ModuleGraph& graph) {
    std::vector<CompilationUnit*> order = graph.programOrder();
    std::unordered_set<std::uint32_t> seen;
    std::vector<CompilationUnit*> out;
    out.reserve(order.size());
    for (CompilationUnit* unit : order) {
        if (unit == nullptr || unit->isPrelude || !unit->ast) continue;
        if (seen.insert(unit->id).second) out.push_back(unit);
    }
    return out;
}

// A lock target may be absolute (older locks) or project-relative (v0.2
// locks). Both forms name the same installed/linked package directory.
std::filesystem::path lockTarget(const std::filesystem::path& projectRoot,
                                 const std::string& target) {
    std::filesystem::path path(target);
    if (path.is_relative()) path = projectRoot / path;
    return path.lexically_normal();
}

// The directory an installed package lives in. Linked packages use their lock
// target; normal installs land under .cp3/packages/<name>.
std::filesystem::path packageRootFor(const std::string& specifier,
                                     const std::filesystem::path& projectRoot) {
    std::filesystem::path scoped;
    if (resolveScopedPackage(projectRoot, specifier, scoped) && !scoped.empty()) return scoped;
    const bool scopedProject = packageLockExists(projectRoot);
    std::vector<LockEntry> entries;
    std::string err;
    if (readLockfile(projectRoot, entries, err)) {
        if (const LockEntry* entry = findLockEntry(entries, specifier)) {
            if ((!scopedProject || isLinkEntry(*entry)) && !entry->target.empty()) {
                const std::filesystem::path target =
                    lockTarget(projectRoot, entry->target);
                std::error_code ec;
                if (std::filesystem::is_directory(target, ec)) return target;
            }
        }
    }
    if (scopedProject || std::filesystem::is_regular_file(projectRoot / "cp3pak.json")) return {};
    return projectRoot / ".cp3" / "packages" / std::filesystem::path(specifier);
}

// Resolves a package's declared `main`. A source package carries its authored
// entry at the path the author wrote (never a generated synonym); the loaded
// unit is treated exactly like an ordinary source unit, so there is no
// separate namespace to honor. The filename fallback covers a package whose
// archive root really does hold `<name>.cp3` while `main` names a subfolder.
std::optional<PackageEntry> packageEntry(
    const std::filesystem::path& root) {
    std::error_code ec;
    if (std::filesystem::is_regular_file(root, ec)) {
        PackageEntry info;
        info.path = root;
        info.root = root.parent_path();
        return info;
    }
    if (!std::filesystem::is_directory(root, ec)) return std::nullopt;

    std::vector<std::filesystem::path> candidates;
    JsonValue manifest;
    std::string err;
    std::string main;
    const bool hasManifest = loadPackageJson(root, manifest, err);
    if (!hasManifest) return std::nullopt;
    main = packageMain(manifest);
    candidates.push_back(root / std::filesystem::path(main));
    const std::filesystem::path mainPath(main);
    if (!mainPath.filename().empty()) {
        candidates.push_back(root / mainPath.filename());
    }

    for (const std::filesystem::path& candidate : candidates) {
        if (!std::filesystem::is_regular_file(candidate, ec)) continue;
        PackageEntry info;
        info.path = candidate;
        info.root = root;
        return info;
    }
    return std::nullopt;
}

std::optional<PackageEntry> resolvePackageEntry(
    const std::string& specifier, const std::filesystem::path& projectRoot) {
    return packageEntry(packageRootFor(specifier, projectRoot));
}

}  // namespace

std::unique_ptr<ModuleGraph> loadModuleGraph(SourceManager& sm, const SourceFile& entry,
                                             DiagnosticSink& sink) {
    const auto nativeOwner = [](const std::filesystem::path& owner, const std::string& id) -> std::filesystem::path {
        const auto cache = derivedNativeOwner(owner);
        std::error_code ec;
        if (!cache.empty() && std::filesystem::is_regular_file(cache / ".cp3" / "native" / id / "native.json", ec))
            return cache;
        return {};
    };
    ModuleLoader loader(sink, resolvePackageEntry, validateProjectManifest,
                        nativeOwner, selectedNativeTarget);
    return loader.load(sm, entry);
}

std::vector<std::string> importedStdModules(const ModuleGraph& graph) {
    std::vector<std::string> modules;
    for (const ModuleDependency& dep : graph.dependencies()) {
        if (dep.resolution == ModuleResolution::Std) {
            modules.push_back(dep.specifier);
        }
    }
    return modules;
}

bool analyzeProgram(Program& program, SemaResult& out, DiagnosticSink& sink,
                    const CompileOptions& compile,
                    const ImportedBindings* imports) {
    SemanticAnalyzer analyzer(sink, compile, imports);
    return analyzer.analyze(program, out);
}

// Splits a "label\nmember\nmember" shape (the shapeText format the
// interface_hash.hpp renderers emit) into the serializer's record struct.
InterfaceClassShape splitShapeText(const std::string& text) {
    InterfaceClassShape shape;
    const std::size_t nl = text.find('\n');
    if (nl == std::string::npos) {
        shape.label = text;
        return shape;
    }
    shape.label = text.substr(0, nl);
    std::size_t at = nl + 1;
    while (at < text.size()) {
        const std::size_t end = text.find('\n', at);
        if (end == std::string::npos) {
            shape.memberText.push_back(text.substr(at));
            break;
        }
        shape.memberText.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return shape;
}

// Computes each emittable unit's interface hash. `ExportSurface` is the same
// structure `analyzeProgramGraph` builds; the builders in interface_hash.hpp
// flatten it into the canonical signature text and `interfaceHashOf` hashes
// it. Deterministic per source and sema state. Used by the incremental
// reuse wiring (per-unit fingerprint of dependency interfaces).
std::unordered_map<std::uint32_t, std::uint64_t> interfaceHashesForProgram(
    const ModuleGraph& graph, const SemaResult& entrySema,
    const std::unordered_map<std::uint32_t, SemaResult>& unitSemas) {
    ExportCollector exports(graph, entrySema, unitSemas);
    std::unordered_map<std::uint32_t, std::uint64_t> out;
    for (CompilationUnit* unit : graph.units()) {
        if (unit == nullptr || !unit->ast) continue;
        if (unit->isPrelude && !unit->isEntry) continue;
        if (semaForUnit(*unit, entrySema, unitSemas) == nullptr) continue;
        const ExportSurface& surface = exports.surfaceOf(*unit);
        std::vector<InterfaceExportEntry> entries;
        std::vector<InterfaceClassShape> classes;
        entries.reserve(surface.named.size() + 1);
        for (const auto& mapping : surface.named) {
            const ImportedBinding& b = mapping.second;
            if (b.classDecl != nullptr) {
                classes.push_back(
                    splitShapeText(classDeclToInterfaceShape(*b.classDecl)));
                continue;
            }
            if (b.interfaceDecl != nullptr) {
                classes.push_back(splitShapeText(
                    interfaceDeclToInterfaceShape(*b.interfaceDecl)));
                continue;
            }
            if (b.aliasDecl != nullptr) {
                classes.push_back(splitShapeText(
                    aliasDeclToInterfaceShape(*b.aliasDecl)));
                continue;
            }
            entries.push_back(importedBindingToEntry(
                mapping.first, b, b.isFunction || !b.isType ? "value" : "type"));
        }
        if (surface.hasDefault) {
            const ImportedBinding& b = surface.defaultExport;
            if (b.classDecl != nullptr) {
                classes.push_back(
                    splitShapeText(classDeclToInterfaceShape(*b.classDecl)));
            } else if (b.interfaceDecl != nullptr) {
                classes.push_back(splitShapeText(
                    interfaceDeclToInterfaceShape(*b.interfaceDecl)));
            } else if (b.aliasDecl != nullptr) {
                classes.push_back(splitShapeText(
                    aliasDeclToInterfaceShape(*b.aliasDecl)));
            } else {
                entries.push_back(
                    importedBindingToEntry("default", b, "default"));
            }
        }
        out[unit->id] = interfaceHashOf(entries, classes);
    }
    return out;
}

bool hasProgramModules(const ModuleGraph& graph) {
    for (const ModuleDependency& dep : graph.dependencies()) {
        if (dep.imported != UINT32_MAX &&
            (dep.resolution == ModuleResolution::Local ||
             dep.resolution == ModuleResolution::Package)) {
            return true;
        }
    }
    return false;
}

void analyzeProgramGraph(ModuleGraph& graph, SemaResult& entrySema,
                         std::unordered_map<std::uint32_t, SemaResult>& unitSemas,
                         DiagnosticSink& sink, const CompileOptions& compile) {
    const std::vector<CompilationUnit*> order = analysisOrder(graph);
    ExportCollector exports(graph, entrySema, unitSemas);
    // Slice A: allowPerfCost is per package - each unit is analyzed under
    // its own packageRoot manifest only (a dependency never inherits the
    // entry's list, and vice versa). Read once per distinct root.
    std::unordered_map<std::string, std::vector<std::string>>
        perfCostByRoot;
    for (CompilationUnit* unit : order) {
        if (unit == nullptr || !unit->ast) continue;
        const ImportedBindings imports = exports.importsFor(*unit);
        SemaResult& out = unit->isEntry ? entrySema : unitSemas[unit->id];
        CompileOptions options = compile;
        {
            const std::string rootKey =
                unit->packageRoot.generic_string();
            const auto cached = perfCostByRoot.find(rootKey);
            if (cached != perfCostByRoot.end()) {
                options.allowPerfCost = cached->second;
            } else {
                std::vector<std::string> categories;
                std::string manifestErr;
                // On a manifest error the loader's package validator has
                // already surfaced it for this root (loadModuleGraph
                // wires validateProjectManifest per packageRoot, and the
                // check/run entry points validate the entry manifest up
                // front); the unit proceeds with an empty list rather
                // than reporting the same manifest twice.
                (void)allowPerfCostForRoot(unit->packageRoot, categories,
                                           manifestErr);
                perfCostByRoot.emplace(rootKey, categories);
                options.allowPerfCost = std::move(categories);
            }
        }
        const std::string packageRoot = unit->packageRoot.generic_string();
        std::erase_if(options.nativeBindings, [&](const NativeBinding& binding) {
            return std::find(binding.packageRoots.begin(), binding.packageRoots.end(), packageRoot) ==
                   binding.packageRoots.end();
        });
        analyzeProgram(*unit->ast, out, sink, options,
                       imports.empty() ? nullptr : &imports);
    }
}

GeneratedModule generateModule(const GenerateModuleInput& input) {
    CodeGenerator codegen(input.sink, input.lineDirectives);
    return codegen.generate(input.program, input.sema, input.moduleName,
                            input.options);
}

GeneratedModule generateProgramModule(const GenerateProgramInput& input) {
    return generateProgram(input);
}

GeneratedProgramModules generateProgramModules(const GenerateProgramInput& input) {
    return cp3::generateProgramModules(input);
}

}  // namespace cp3::cli
