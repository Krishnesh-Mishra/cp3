// =============================================================================
// src/cli/src/pkg/signatures.cpp - `index.cp3` generation DEFINITIONS.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/signatures.hpp.
//
// The rewrite is source-span based: declarations are copied from the original
// text with their bodies cut out at the body's own span, so parameter names,
// annotations, generic parameters and formatting survive exactly as written.
// It is deliberately conservative - anything the walk does not recognize is
// either copied verbatim (declarations) or dropped (runtime statements).
// =============================================================================
#include "detail/pkg/signatures.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "cp3/host/native_types.hpp"
#include "cp3/host/options.hpp"

namespace cp3::cli {

namespace {

std::string trimmed(std::string_view text) {
    while (!text.empty() &&
           (text.front() == ' ' || text.front() == '\t' || text.front() == '\n' ||
            text.front() == '\r')) {
        text.remove_prefix(1);
    }
    while (!text.empty() &&
           (text.back() == ' ' || text.back() == '\t' || text.back() == '\n' ||
            text.back() == '\r')) {
        text.remove_suffix(1);
    }
    return std::string(text);
}

// -----------------------------------------------------------------------------
// Declaration text through the start of its body, closed with `;` - i.e. the
// signature. Declarations without a body are copied as written.
std::string withoutBody(const SourceFile& file, const Node& decl,
                        const Node* body) {
    if (body == nullptr || body->span.begin.offset <= decl.span.begin.offset) {
        return trimmed(file.slice(decl.span)) + ";";
    }
    const SourceSpan head = SourceManager::makeSpan(
        &file, decl.span.begin.offset, body->span.begin.offset);
    return trimmed(file.slice(head)) + ";";
}

// A class with every method/constructor/accessor body elided.
std::string stripClass(const SourceFile& file, const ClassDeclaration& cls) {
    if (cls.members.empty()) return trimmed(file.slice(cls.span));
    std::string out;
    const SourceSpan head = SourceManager::makeSpan(
        &file, cls.span.begin.offset, cls.members.front()->span.begin.offset);
    out += trimmed(file.slice(head));
    for (const ClassMemberPtr& member : cls.members) {
        out += "\n  ";
        switch (member->kind) {
            case NodeKind::MethodDeclaration: {
                const auto& method =
                    static_cast<const MethodDeclaration&>(*member);
                out += withoutBody(file, method, method.body.get());
                break;
            }
            case NodeKind::ConstructorDeclaration: {
                const auto& ctor =
                    static_cast<const ConstructorDeclaration&>(*member);
                out += withoutBody(file, ctor, ctor.body.get());
                break;
            }
            case NodeKind::AccessorDeclaration: {
                const auto& accessor =
                    static_cast<const AccessorDeclaration&>(*member);
                out += withoutBody(file, accessor, accessor.body.get());
                break;
            }
            case NodeKind::StaticBlock: {
                // Runtime initialization, not surface: keep the marker, drop
                // the body (its text is copied verbatim by `default` below,
                // which would also leak un-rewritten annotations).
                const auto& block =
                    static_cast<const StaticBlock&>(*member);
                if (block.body &&
                    block.body->span.begin.offset > member->span.begin.offset) {
                    const SourceSpan head = SourceManager::makeSpan(
                        &file, member->span.begin.offset,
                        block.body->span.begin.offset);
                    out += trimmed(file.slice(head)) + "}";
                } else {
                    out += trimmed(file.slice(member->span));
                }
                break;
            }
            default:
                out += trimmed(file.slice(member->span));
                break;
        }
    }
    out += "\n}";
    return out;
}

// Adds the `export` keyword unless the copied declaration text already
// carries it. The AST sometimes stores the keyword in the declaration span and
// sometimes only flags `isExported`; both forms end up with exactly one prefix.
std::string ensureExported(std::string text) {
    if (text.rfind("export ", 0) == 0 || text.rfind("export\t", 0) == 0) {
        return text;
    }
    return "export " + text;
}

std::string stripStatement(const SourceFile& file, const Stmt& stmt,
                           const std::vector<std::string>& forceExports);

bool isForceExported(const std::vector<std::string>& forceExports,
                     const std::string& name) {
    return std::find(forceExports.begin(), forceExports.end(), name) !=
           forceExports.end();
}

std::string stripStatement(const SourceFile& file, const Stmt& stmt,
                           const std::vector<std::string>& forceExports) {
    switch (stmt.kind) {
        case NodeKind::FunctionDeclaration: {
            const auto& fn = static_cast<const FunctionDeclaration&>(stmt);
            const std::string text = withoutBody(file, fn, fn.body.get());
            return fn.isExported ? ensureExported(text) : text;
        }
        case NodeKind::ClassDeclaration: {
            const auto& cls = static_cast<const ClassDeclaration&>(stmt);
            const std::string text = stripClass(file, cls);
            // A class reached through the default export (`export default
            // { Counter }` / `export default Counter`) or an export list
            // (`export { Counter }`) is surfaced as a real named export here,
            // so a consumer can `import { Counter } from "<pkg>"` and
            // `new` it. The default-object member path
            // (`new pkg.Counter()`) keeps the generated default export
            // verbatim; this named surface is what type-checks against the
            // class type without the CP3401 default-object class-value
            // rejection. `ensureExported` is idempotent, so an already
            // exported class is not doubled.
            if (cls.isExported || isForceExported(forceExports, cls.name)) {
                return ensureExported(text);
            }
            return text;
        }
        case NodeKind::ExportDeclaration: {
            const auto& exp = static_cast<const ExportDeclaration&>(stmt);
            if (exp.declaration) {
                return ensureExported(
                    stripStatement(file, *exp.declaration, forceExports));
            }
            // `export default { ... }` stays verbatim (see the class note
            // above: its classes are also available as named exports).
            if (exp.kind == ExportKind::Default) {
                return trimmed(file.slice(stmt.span));
            }
            if (exp.kind == ExportKind::Named && exp.source.empty()) {
                // Specifiers that are force-exported classes are already
                // surfaced as `export class <Name>` on their own
                // declaration; re-exporting the same name would be a
                // duplicate-export error, so they are dropped here.
                // Re-exports with a source (`export { x } from "m"`) keep
                // their `from` clause verbatim below.
                std::vector<std::string> parts;
                for (const ExportSpecifierPtr& spec : exp.specifiers) {
                    if (!spec) continue;
                    if (isForceExported(forceExports, spec->local)) continue;
                    std::string part = spec->local;
                    if (!spec->exported.empty() &&
                        spec->exported != spec->local) {
                        part += " as " + spec->exported;
                    }
                    parts.push_back(part);
                }
                if (parts.empty()) return {};
                std::string text = "export { ";
                for (std::size_t i = 0; i < parts.size(); ++i) {
                    if (i != 0) text += ", ";
                    text += parts[i];
                }
                text += " };";
                return text;
            }
            // `export default { ... }`, re-exports with a source and
            // `export * ...` are part of the surface exactly as written.
            return trimmed(file.slice(stmt.span));
        }
        case NodeKind::VariableDeclaration:
        case NodeKind::ImportDeclaration:
        case NodeKind::InterfaceDeclaration:
        case NodeKind::EnumDeclaration:
        case NodeKind::TypeAliasDeclaration:
            return trimmed(file.slice(stmt.span));
        default:
            // Runtime statements (control flow, calls) are not surface.
            return {};
    }
}

// Names of top-level classes the package surfaces through its default export
// (`export default Counter`, `export default { Counter }`) or an export list
// (`export { Counter }`). These names are force-exported by the stripper.
// `export default class Counter {}` is parsed as a Default export carrying
// the class declaration.
void collectExportedClassNames(const Expr* expr,
                               std::vector<std::string>& out) {
    if (expr == nullptr) return;
    if (expr->kind == NodeKind::Identifier) {
        const std::string& name = static_cast<const Identifier*>(expr)->name;
        if (!name.empty() &&
            std::find(out.begin(), out.end(), name) == out.end()) {
            out.push_back(name);
        }
        return;
    }
    if (expr->kind == NodeKind::ObjectLiteral) {
        for (const ObjectPropertyPtr& prop :
             static_cast<const ObjectLiteral*>(expr)->properties) {
            if (!prop) continue;
            // Shorthand (`{ a }`) and value form (`{ a: a }`) both carry the
            // class name as the value identifier.
            const Expr* value = prop->value.get();
            if (value == nullptr && prop->key) value = prop->key.get();
            collectExportedClassNames(value, out);
        }
    }
}

std::vector<std::string> forceExportClassNames(const Program& program) {
    // Only names that are real top-level classes can be force-exported: a
    // function value reached through the same default object (`export
    // default { add }`) or an export list (`export { add }`) keeps its
    // original form and must not be dropped by the Named filter.
    std::vector<std::string> classNames;
    for (const StmtPtr& stmt : program.body) {
        if (!stmt) continue;
        const Stmt* decl = stmt.get();
        if (decl->kind == NodeKind::ExportDeclaration) {
            const auto& exp = static_cast<const ExportDeclaration*>(decl)->declaration;
            if (exp && exp->kind == NodeKind::ClassDeclaration) {
                const std::string& name =
                    static_cast<const ClassDeclaration&>(*exp).name;
                if (!name.empty() &&
                    std::find(classNames.begin(), classNames.end(), name) ==
                        classNames.end()) {
                    classNames.push_back(name);
                }
            }
            continue;
        }
        if (decl->kind == NodeKind::ClassDeclaration) {
            const std::string& name =
                static_cast<const ClassDeclaration*>(decl)->name;
            if (!name.empty() &&
                std::find(classNames.begin(), classNames.end(), name) ==
                    classNames.end()) {
                classNames.push_back(name);
            }
        }
    }
    std::vector<std::string> referenced;
    for (const StmtPtr& stmt : program.body) {
        if (!stmt || stmt->kind != NodeKind::ExportDeclaration) continue;
        const auto& exp = static_cast<const ExportDeclaration&>(*stmt);
        if (exp.kind == ExportKind::Default && exp.defaultExpr) {
            collectExportedClassNames(exp.defaultExpr.get(), referenced);
        }
        if (exp.kind == ExportKind::Named && exp.source.empty()) {
            for (const ExportSpecifierPtr& spec : exp.specifiers) {
                if (!spec || spec->local.empty()) continue;
                if (std::find(referenced.begin(), referenced.end(), spec->local) ==
                    referenced.end()) {
                    referenced.push_back(spec->local);
                }
            }
        }
    }
    std::vector<std::string> out;
    for (const std::string& name : referenced) {
        if (std::find(classNames.begin(), classNames.end(), name) !=
            classNames.end()) {
            out.push_back(name);
        }
    }
    return out;
}

}  // namespace

bool hasDefaultExport(const Program& program) {
    for (const StmtPtr& stmt : program.body) {
        if (stmt->kind != NodeKind::ExportDeclaration) continue;
        const auto& exp = static_cast<const ExportDeclaration&>(*stmt);
        if (exp.kind == ExportKind::Default) return true;
    }
    return false;
}

bool hasPackageExportSurface(const Program& program) {
    if (hasDefaultExport(program)) return true;
    for (const StmtPtr& stmt : program.body) {
        if (!stmt || stmt->kind != NodeKind::ExportDeclaration) continue;
        const auto& exp = static_cast<const ExportDeclaration&>(*stmt);
        if (exp.declaration != nullptr) return true;
        if (exp.kind == ExportKind::Named && !exp.specifiers.empty()) {
            return true;
        }
        if (exp.kind == ExportKind::ReExportNamed ||
            exp.kind == ExportKind::ReExportAll) {
            return true;
        }
    }
    return false;
}

std::string stripToSignatures(const SourceFile& file, const Program& program) {
    const std::vector<std::string> forceExports = forceExportClassNames(program);
    std::string out;
    out += "// index.cp3 - generated by cp3c from ";
    out += std::filesystem::path(file.path).filename().string();
    out += "; exported signatures and types only.\n";
    out += "// Do not edit: `cp3c build` regenerates this file for the .cp3pak.\n";
    for (const StmtPtr& stmt : program.body) {
        if (!stmt) continue;
        const std::string text = stripStatement(file, *stmt, forceExports);
        if (text.empty()) continue;
        out += "\n";
        out += text;
        out += "\n";
    }
    return out;
}

}  // namespace cp3::cli
