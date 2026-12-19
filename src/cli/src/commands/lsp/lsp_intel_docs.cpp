// =============================================================================
// src/cli/src/commands/lsp_intel_docs.cpp - the documentation the editor shows.
//
// OWNERSHIP: cli module (src/cli/**). Implements detail/lsp_intel_docs.hpp.
//
// Two sources, one rendering:
//   * the doc comments sema parsed into `SemaResult::docs` (a JSDoc-style
//     comment above a declaration);
//   * the std member tables (the documented signature and description of
//     every `console.log`, `Math.abs`, `map.get`, ... the compiler knows).
//
// A member the tables do not document is not silently blank: the answer says
// so, so the gap is visible instead of looking like "there is nothing to
// say about this".
// =============================================================================
#include "detail/lsp/lsp_intel_docs.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cp3/core/analysis.hpp"
#include "cp3/core/ast.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "cp3/host/options.hpp"
#include "cp3/std_surface.hpp"
#include "cp3/core/types.hpp"

#include "detail/toolchain/pipeline.hpp"

namespace cp3::cli {
namespace {

// The text shown for a symbol the compiler knows but cannot describe.
std::string missingDocText(const std::string& what) {
    return "_No documentation available for `" + what + "`._";
}

// True when `member` is one of `names`.
bool contains(const std::vector<std::string>& names, const std::string& member) {
    for (const std::string& name : names) {
        if (name == member) return true;
    }
    return false;
}

// True when the document imports `name` from a std module - the namespace
// binding of `import console from "std/console"` and the named binding of
// `import { env } from "std/env"`.
bool isStdNamespace(const AnalyzedDocument& document, const std::string& name) {
    if (document.entry == nullptr || document.entry->ast == nullptr) return false;
    for (const StmtPtr& statement : document.entry->ast->body) {
        if (statement == nullptr) continue;
        if (statement->kind != NodeKind::ImportDeclaration) continue;
        const auto& import = static_cast<const ImportDeclaration&>(*statement);
        if (import.source.rfind("std/", 0) != 0) continue;
        if (import.defaultBinding == name || import.namespaceBinding == name) {
            return true;
        }
        for (const ImportSpecifierPtr& specifier : import.specifiers) {
            if (specifier == nullptr) continue;
            if (specifier->local == name || specifier->imported == name) {
                return true;
            }
        }
    }
    return false;
}

// The binding name of a parameter: the identifier it binds, the argument of
// a rest parameter, nothing for a pattern.
std::string parameterBindingName(const Parameter& parameter) {
    const Node* name = parameter.name.get();
    if (name == nullptr) return std::string();
    if (name->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*name).name;
    }
    if (name->kind == NodeKind::RestElement) {
        const auto& rest = static_cast<const RestElement&>(*name);
        if (rest.argument != nullptr && rest.argument->kind == NodeKind::Identifier) {
            return static_cast<const Identifier&>(*rest.argument).name;
        }
    }
    return std::string();
}

const SemaResult* semaForFile(const AnalyzedDocument& document,
                              const SourceFile* file) {
    if (file == nullptr) return nullptr;
    if (file == document.file) return &document.sema;
    if (!document.graph) return nullptr;
    for (const CompilationUnit* unit : document.graph->units()) {
        if (unit == nullptr || unit->file != file) continue;
        const auto found = document.unitSemas.find(unit->id);
        return found == document.unitSemas.end() ? nullptr : &found->second;
    }
    return nullptr;
}

const Expr* memberKey(const Node& member) {
    switch (member.kind) {
        case NodeKind::MethodDeclaration:
            return static_cast<const MethodDeclaration&>(member).key.get();
        case NodeKind::PropertyDeclaration:
            return static_cast<const PropertyDeclaration&>(member).key.get();
        case NodeKind::AccessorDeclaration:
            return static_cast<const AccessorDeclaration&>(member).key.get();
        case NodeKind::PropertySignature:
            return static_cast<const PropertySignature&>(member).key.get();
        case NodeKind::MethodSignature:
            return static_cast<const MethodSignature&>(member).key.get();
        default:
            return nullptr;
    }
}

const DocComment* memberDocByKey(const AnalyzedDocument& document,
                                std::uint32_t nodeId) {
    if (!document.entry || !document.entry->ast) return nullptr;
    const DocComment* result = nullptr;
    forEachNode(*document.entry->ast, [&](const Node& node) {
        if (result != nullptr) return;
        const Expr* key = memberKey(node);
        if (key != nullptr && key->nodeId == nodeId) {
            result = declarationDoc(document, node);
        }
    });
    return result;
}

const TypeNode* receiverAnnotation(const AnalyzedDocument& document,
                                   const Expr& receiver) {
    if (receiver.kind != NodeKind::Identifier || !document.entry ||
        !document.entry->ast) {
        return nullptr;
    }
    const auto binding = document.sema.resolvedBindings.find(receiver.nodeId);
    if (binding == document.sema.resolvedBindings.end()) return nullptr;
    const TypeNode* annotation = nullptr;
    forEachNode(*document.entry->ast, [&](const Node& node) {
        if (annotation != nullptr) return;
        if (node.kind == NodeKind::Parameter) {
            const auto& param = static_cast<const Parameter&>(node);
            if (param.nodeId == binding->second ||
                (param.name && param.name->nodeId == binding->second)) {
                annotation = param.type.get();
            }
        } else if (node.kind == NodeKind::VariableDeclarator) {
            const auto& declarator = static_cast<const VariableDeclarator&>(node);
            if (declarator.nodeId == binding->second ||
                (declarator.id && declarator.id->nodeId == binding->second)) {
                annotation = declarator.type.get();
            }
        }
    });
    return annotation;
}

std::optional<ExportedDeclaration> importedUnitFor(
    const AnalyzedDocument& document, const CompilationUnit& unit,
    const std::string& name) {
    if (!document.graph || !unit.file || !unit.ast || name.empty()) return std::nullopt;
    const auto* import = importForName(*unit.ast, name, *unit.file);
    if (import == nullptr) return std::nullopt;
    const auto* dependency = dependencyFor(*document.graph, unit.id, import->source);
    if (dependency == nullptr || !dependency->resolved ||
        (dependency->resolution != ModuleResolution::Local &&
         dependency->resolution != ModuleResolution::Package)) {
        return std::nullopt;
    }
    CompilationUnit* imported = document.graph->unit(dependency->imported);
    for (const auto& specifier : import->specifiers) {
        if (specifier && (specifier->local.empty() ? specifier->imported
                                                   : specifier->local) == name) {
            return resolveExportChain(*document.graph, imported, specifier->imported, false);
        }
    }
    if (import->defaultBinding != name) return std::nullopt;
    return resolveExportChain(*document.graph, imported, "", true);
}

const Node* typeDeclaration(const AnalyzedDocument& document,
                            const CompilationUnit& unit, const std::string& name) {
    if (unit.ast == nullptr) return nullptr;
    const Node* found = nullptr;
    forEachNode(*unit.ast, [&](const Node& node) {
        if ((node.kind == NodeKind::ClassDeclaration &&
             static_cast<const ClassDeclaration&>(node).name == name) ||
            (node.kind == NodeKind::InterfaceDeclaration &&
             static_cast<const InterfaceDeclaration&>(node).name == name) ||
            (node.kind == NodeKind::TypeAliasDeclaration &&
             static_cast<const TypeAliasDeclaration&>(node).name == name)) {
            found = &node;
        }
    });
    if (found != nullptr) return found;
    const auto imported = importedUnitFor(document, unit, name);
    return imported ? imported->declaration : nullptr;
}

const CompilationUnit* unitForFile(const AnalyzedDocument& document,
                                   const SourceFile* file) {
    if (!document.graph || file == nullptr) return nullptr;
    for (const CompilationUnit* unit : document.graph->units()) {
        if (unit && unit->file == file) return unit;
    }
    return nullptr;
}

template<class Members>
const Node* namedMember(const Members& members, const std::string& name) {
    for (const auto& node : members) {
        if (node && keyName(memberKey(*node)) == name) return node.get();
    }
    return nullptr;
}

const Node* memberDeclaration(const AnalyzedDocument& document,
                              const Node& owner, const std::string& name,
                              unsigned depth) {
    if (depth == 0) return nullptr;
    const auto follow = [&](const TypePtr& base) -> const Node* {
        if (!base || base->kind != NodeKind::NamedType) return nullptr;
        const auto* unit = unitForFile(document, owner.span.file);
        if (!unit) return nullptr;
        const Node* decl = typeDeclaration(document, *unit,
            static_cast<const NamedType&>(*base).name);
        return decl ? memberDeclaration(document, *decl, name, depth - 1) : nullptr;
    };
    if (owner.kind == NodeKind::ClassDeclaration) {
        const auto& cls = static_cast<const ClassDeclaration&>(owner);
        if (const Node* member = namedMember(cls.members, name)) return member;
        return follow(cls.extendsType);
    }
    if (owner.kind == NodeKind::InterfaceDeclaration) {
        const auto& interface = static_cast<const InterfaceDeclaration&>(owner);
        if (const Node* member = namedMember(interface.members, name)) return member;
        for (const auto& base : interface.extendsTypes) {
            if (const Node* member = follow(base)) return member;
        }
    }
    if (owner.kind == NodeKind::ObjectType) {
        return namedMember(static_cast<const ObjectType&>(owner).members, name);
    }
    if (owner.kind == NodeKind::TypeAliasDeclaration) {
        const auto& alias = static_cast<const TypeAliasDeclaration&>(owner);
        if (alias.type && alias.type->kind == NodeKind::ObjectType) {
            return namedMember(static_cast<const ObjectType&>(*alias.type).members, name);
        }
        return follow(alias.type);
    }
    return nullptr;
}

std::string docText(const std::string& type, const std::string& text) {
    if (type.empty()) return text;
    return "`" + type + "`" + (text.empty() ? "" : " " + text);
}

std::string docLink(std::string_view target, std::string_view label,
                    const DocComment& doc, const AnalyzedDocument* document) {
    if (label.empty()) label = target;
    std::string uri;
    if ((target.starts_with("https://") || target.starts_with("http://")) &&
        target.find_first_of("<> \t\r\n") == std::string_view::npos) {
        uri = target;
    } else if (document && doc.source.valid()) {
        SourceSpan location;
        const auto* unit = unitForFile(*document, doc.source.file);
        const auto* sema = semaForFile(*document, doc.source.file);
        const std::string name(target);
        if (unit) {
            const std::size_t dot = name.find_first_of(".#");
            if (dot != std::string::npos && dot > 0) {
                const Node* owner = typeDeclaration(*document, *unit, name.substr(0, dot));
                const std::string memberName = name.substr(dot + 1);
                if (owner != nullptr) {
                    if (const Node* member = memberDeclaration(*document, *owner, memberName, 32)) {
                        location = nameSpanIn(member->span, memberName);
                    }
                }
            } else if (const auto imported = importedUnitFor(*document, *unit, name)) {
                location = nameSpanIn(imported->declaration->span, imported->name);
            }
        }
        if (!location.valid() && sema) {
            const SymbolInfo* symbol = nearestSymbolAt(*sema, name, *doc.source.file,
                                                        doc.source.begin.offset);
            if (symbol != nullptr) location = nameSpanIn(symbol->span, name);
        }
        if (!location.valid() && unit) {
            if (const Node* declaration = typeDeclaration(*document, *unit, name)) {
                location = nameSpanIn(declaration->span, name);
            } else if (const auto exported =
                           resolveExportChain(*document->graph,
                               document->graph->unit(unit->id), name, false)) {
                location = nameSpanIn(exported->declaration->span, exported->name);
            }
        }
        if (location.valid()) {
            uri = lsp::pathToUri(location.file->canonicalPath) + "#L" +
                  std::to_string(location.begin.line) + "," +
                  std::to_string(location.begin.column);
        }
    }
    if (uri.empty()) return "`" + std::string(label) + "`";
    std::string escaped;
    for (char c : label) {
        if (c == '[' || c == ']' || c == '\\') escaped += '\\';
        escaped += c;
    }
    return "[" + escaped + "](<" + uri + ">)";
}

std::string inlineLinks(const std::string& text, const DocComment& doc,
                        const AnalyzedDocument* document) {
    std::string result;
    std::size_t codeTicks = 0;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '`') {
            const std::size_t begin = i;
            while (i < text.size() && text[i] == '`') ++i;
            const std::size_t run = i - begin;
            if (codeTicks == 0) codeTicks = run;
            else if (codeTicks == run) codeTicks = 0;
            result.append(text, begin, run);
            continue;
        }
        if (codeTicks == 0 && text.compare(i, 7, "{@link ") == 0) {
            const std::size_t begin = i + 7;
            const std::size_t end = text.find('}', begin);
            const std::size_t split = text.find_first_of("| \t", begin);
            const std::size_t newline = text.find('\n', begin);
            if (end != std::string::npos && end > begin && end < newline) {
                const std::string_view body(text.data() + begin, end - begin);
                const bool hasLabel = split < end;
                const auto target = body.substr(0, hasLabel ? split - begin : body.size());
                std::string_view label;
                if (hasLabel) {
                    const std::size_t first = text.find_first_not_of("| \t", split);
                    if (first < end) label = std::string_view(text).substr(first, end - first);
                }
                result += docLink(target, label, doc, document);
                i = end + 1;
                continue;
            }
        }
        result += text[i++];
    }
    return result;
}

std::string renderExample(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    if (text.compare(first, 3, "```") == 0 || text.compare(first, 3, "~~~") == 0) {
        return text.substr(first);
    }
    std::size_t size = 3;
    std::size_t run = 0;
    for (char c : text) {
        run = c == '`' ? run + 1 : 0;
        if (run >= size) size = run + 1;
    }
    const std::string fence(size, '`');
    return fence + "cp3\n" + text + "\n" + fence;
}

}  // namespace

// =============================================================================
// Rendering
// =============================================================================
std::string renderDocComment(const DocComment& doc,
                             const AnalyzedDocument* document) {
    std::string out = inlineLinks(doc.summary, doc, document);
    const auto section = [&](const std::string& label) {
        if (!out.empty()) out += "\n\n";
        out += "**" + label + "**";
    };
    if (!doc.params.empty()) {
        section("Parameters");
        out += '\n';
        for (const DocParam& param : doc.params) {
            out += "\n- `" + param.name + "`";
            const std::string body = docText(param.type, inlineLinks(param.text, doc, document));
            if (!body.empty()) out += " - " + body;
        }
    }
    for (const DocTag& tag : doc.tags) {
        std::string heading;
        if (tag.name == "returns") heading = "Returns";
        else if (tag.name == "throws") heading = "Throws";
        else if (tag.name == "deprecated") heading = "Deprecated";
        else if (tag.name == "example") heading = "Example";
        else if (tag.name == "see") heading = "See also";
        else if (tag.name == "remarks") heading = "Remarks";
        else if (tag.name == "since") heading = "Since";
        else if (tag.name == "default") heading = "Default";
        else if (tag.name == "type") heading = "Type";
        else if (tag.name == "template" || tag.name == "typeParam") heading = "Type parameter";
        else if (tag.name == "property") heading = "Property";
        else heading = "@" + tag.name;
        section(heading);
        std::string body;
        if (tag.name == "example") {
            body = renderExample(tag.text);
        } else if (tag.name == "see" && !tag.text.empty() &&
                   tag.text.find_first_of(" \t\r\n{}[]()") == std::string::npos) {
            body = docLink(tag.text, {}, doc, document);
        } else {
            body = docText(tag.type, inlineLinks(tag.text, doc, document));
        }
        if (!body.empty()) out += "\n\n" + body;
    }
    return out;
}

void applyCompletionDoc(lsp::CompletionCandidate& candidate,
                        const DocComment& doc,
                        const AnalyzedDocument& document) {
    candidate.documentation = renderDocComment(doc, &document);
    candidate.deprecated = doc.deprecated;
}

std::string renderStdDoc(const std::string& signature, const std::string& body) {
    if (signature.empty()) return body;
    if (body.empty()) return "`" + signature + "`";
    return "`" + signature + "`\n\n" + body;
}

// =============================================================================
// The lookups
// =============================================================================
const DocComment* docCommentAt(const AnalyzedDocument& document,
                               const std::string& name, std::uint32_t offset) {
    if (name.empty() || document.file == nullptr) return nullptr;
    const SymbolInfo* symbol =
        nearestSymbolAt(document.sema, name, *document.file, offset);
    if (symbol == nullptr) return nullptr;
    const auto found = document.sema.docs.find(symbol->declNodeId);
    if (found == document.sema.docs.end()) return nullptr;
    return &found->second;
}

static const Node* documentedOwner(const AnalyzedDocument& document,
                                   const Expr* receiver, const Type* type) {
    if (!document.entry) return nullptr;
    const TypeNode* annotation = receiver ? receiverAnnotation(document, *receiver) : nullptr;
    if (annotation && annotation->kind == NodeKind::ObjectType) {
        return annotation;
    }
    std::string owner;
    if (annotation && annotation->kind == NodeKind::NamedType) {
        owner = static_cast<const NamedType&>(*annotation).name;
    } else if (type && type->kind == TypeKind::Class) {
        owner = type->name;
    }
    if (owner.empty()) return nullptr;
    const Node* declaration = typeDeclaration(document, *document.entry, owner);
    if (declaration == nullptr && type && type->kind == TypeKind::Class) {
        // A value can have a class type returned by an imported function even
        // when the class itself is not directly imported.
        for (const CompilationUnit* unit : reachableUnitsFor(document)) {
            if (unit == document.entry) continue;
            const Node* found = typeDeclaration(document, *unit, owner);
            if (found == nullptr) continue;
            if (declaration != nullptr && declaration != found) return nullptr;
            declaration = found;
        }
    }
    return declaration;
}

const Node* documentedMember(const AnalyzedDocument& document,
                             const Expr* receiver, const Type* type,
                             const std::string& member) {
    const Node* owner = documentedOwner(document, receiver, type);
    return owner ? memberDeclaration(document, *owner, member, 32) : nullptr;
}

void applyMemberCompletionDocs(const AnalyzedDocument& document,
                               const Expr* receiver, const Type* type,
                               std::vector<lsp::CompletionCandidate>& candidates) {
    const Node* owner = documentedOwner(document, receiver, type);
    if (owner == nullptr) return;
    for (auto& candidate : candidates) {
        const Node* member = memberDeclaration(document, *owner, candidate.label, 32);
        if (member == nullptr) continue;
        if (const DocComment* doc = declarationDoc(document, *member)) {
            applyCompletionDoc(candidate, *doc, document);
        }
    }
}

const Type* receiverTypeEndingAt(const AnalyzedDocument& document,
                                 std::uint32_t offset) {
    if (document.entry == nullptr || document.entry->ast == nullptr) return nullptr;
    const Node* best = nullptr;
    forEachNode(*document.entry->ast, [&](const Node& node) {
        if (!node.span.valid() || node.span.file != document.file) return;
        if (node.span.end.offset != offset) return;
        if (best == nullptr || node.span.length() > best->span.length()) {
            best = &node;
        }
    });
    if (best == nullptr) return nullptr;
    return document.sema.typeOf(best->nodeId);
}

std::string completionMemberDoc(const std::string& namespaceName,
                                const Type* receiverType,
                                const std::string& member) {
    if (!namespaceName.empty()) {
        const StdMemberDoc doc = stdNamespaceMemberDoc(namespaceName, member);
        if (!doc.empty()) {
            return renderStdDoc(namespaceName + "." + doc.signature, doc.body);
        }
        return missingDocText(namespaceName + "." + member);
    }
    if (receiverType != nullptr && receiverType->kind == TypeKind::Object &&
        contains(networkObjectMemberNames(receiverType->name), member)) {
        const StdMemberDoc doc = networkObjectMemberDoc(
            receiverType->name, member);
        if (!doc.empty()) return renderStdDoc(doc.signature, doc.body);
        return missingDocText(receiverType->name + "." + member);
    }
    if (receiverType == nullptr) return "";
    if (receiverType->kind == TypeKind::Class) {
        const StdMemberDoc doc =
            stdInstanceMemberDoc(receiverType->name, member);
        if (!doc.empty()) {
            return renderStdDoc(receiverType->name + "." + doc.signature,
                                doc.body);
        }
        if (contains(stdInstanceMemberNames(receiverType->name), member)) {
            return missingDocText(receiverType->name + "." + member);
        }
    }
    if (receiverType->kind == TypeKind::Array) {
        const StdMemberDoc doc = stdArrayMemberDoc(member);
        if (!doc.empty()) return renderStdDoc(doc.signature, doc.body);
        return missingDocText("array." + member);
    }
    if (receiverType->kind == TypeKind::F64) {
        const StdMemberDoc doc = stdInstanceMemberDoc("f64", member);
        if (!doc.empty()) return renderStdDoc(doc.signature, doc.body);
        return missingDocText("number." + member);
    }
    if (receiverType->kind == TypeKind::Boolean) {
        const StdMemberDoc doc = stdInstanceMemberDoc("Boolean", member);
        if (!doc.empty()) return renderStdDoc(doc.signature, doc.body);
        return missingDocText("boolean." + member);
    }
    if (receiverType->kind == TypeKind::String) {
        const StdMemberDoc doc = stdStringMemberDoc(member);
        if (!doc.empty()) return renderStdDoc(doc.signature, doc.body);
        return missingDocText("string." + member);
    }
    return "";
}

std::vector<std::string> parameterDocs(const AnalyzedDocument& document,
                                       const DocComment& doc,
                                       const ParamList& params) {
    std::vector<std::string> result(params.size());
    for (std::size_t i = 0; i < params.size(); ++i) {
        if (!params[i]) continue;
        const std::string name = parameterBindingName(*params[i]);
        for (const DocParam& entry : doc.params) {
            if (entry.name != name) continue;
            result[i] = docText(entry.type, inlineLinks(entry.text, doc, &document));
            break;
        }
    }
    return result;
}

// =============================================================================
// The answers
// =============================================================================
std::optional<ExportedDeclaration> importedUnitFor(
    const AnalyzedDocument& document, const std::string& name) {
    return document.entry ? importedUnitFor(document, *document.entry, name) : std::nullopt;
}

const DocComment* declarationDoc(const AnalyzedDocument& document,
                                const Node& declaration) {
    const SemaResult* sema = semaForFile(document, declaration.span.file);
    if (sema == nullptr) return nullptr;
    const auto doc = sema->docs.find(declaration.nodeId);
    return doc == sema->docs.end() ? nullptr : &doc->second;
}

const DocComment* importedDocCommentOf(const AnalyzedDocument& document,
                                      const std::string& name) {
    const auto imported = importedUnitFor(document, name);
    return imported ? declarationDoc(document, *imported->declaration) : nullptr;
}

static const DocComment* bindingDoc(const AnalyzedDocument& document,
                                    std::uint32_t id, const std::string& name) {
    const auto doc = document.sema.docs.find(id);
    if (doc != document.sema.docs.end()) return &doc->second;
    if (name.empty() || !document.entry || !document.entry->ast || !document.file) return nullptr;
    if (id == 0) return importedDocCommentOf(document, name);
    const auto binding = document.sema.symbols.find(id);
    if (binding == document.sema.symbols.end()) return nullptr;
    const auto* import = importForName(*document.entry->ast, name, *document.file);
    if (import == nullptr || binding->second.span.begin.offset < import->span.begin.offset ||
        binding->second.span.begin.offset >= import->span.end.offset) return nullptr;
    return importedDocCommentOf(document, name);
}

void appendDeprecatedUses(const AnalyzedDocument& document,
                          std::vector<lsp::RawDiagnostic>& diagnostics) {
    if (!analysisReady(document)) return;
    const auto hasDeprecatedDocs = [](const SemaResult& sema) {
        return std::any_of(sema.docs.begin(), sema.docs.end(), [](const auto& entry) {
            return entry.second.deprecated;
        });
    };
    if (!hasDeprecatedDocs(document.sema) &&
        std::none_of(document.unitSemas.begin(), document.unitSemas.end(),
            [&](const auto& entry) { return hasDeprecatedDocs(entry.second); })) return;

    forEachNode(*document.entry->ast, [&](const Node& node) {
        if (!node.span.valid() || node.span.file != document.file) return;
        const DocComment* doc = nullptr;
        std::string name;
        SourceSpan span = node.span;
        if (node.kind == NodeKind::Identifier) {
            const auto binding = document.sema.resolvedBindings.find(node.nodeId);
            if (binding == document.sema.resolvedBindings.end()) return;
            name = static_cast<const Identifier&>(node).name;
            doc = bindingDoc(document, binding->second, name);
        } else if (node.kind == NodeKind::MemberExpr) {
            const auto& member = static_cast<const MemberExpr&>(node);
            if (!member.object || member.property.empty()) return;
            name = member.property;
            const Type* type = document.sema.typeOf(member.object->nodeId);
            const Node* declaration = documentedMember(document, member.object.get(), type, name);
            if (declaration == nullptr) return;
            doc = declarationDoc(document, *declaration);
            if (name.size() > span.length()) return;
            const auto start = span.end.offset - static_cast<std::uint32_t>(name.size());
            if (document.file->text.compare(start, name.size(), name) != 0) return;
            span.begin = document.file->positionAt(start);
        }
        if (doc == nullptr || !doc->deprecated) return;
        lsp::RawDiagnostic hint;
        hint.severity = 4;
        hint.deprecated = true;
        hint.line = span.begin.line;
        hint.column = span.begin.column;
        hint.endLine = span.end.line;
        hint.endColumn = span.end.column;
        hint.message = name + " is deprecated.";
        diagnostics.push_back(std::move(hint));
    });
}

DocAnswer stdMemberDocAt(const AnalyzedDocument& document,
                          const MemberExpr& member) {
    DocAnswer answer;
    const Expr* receiver = member.object.get();
    if (receiver == nullptr) return answer;

    // A std VALUE receiver: a Date, a Map, a Set, an array or a string.
    const Type* type = document.sema.typeOf(receiver->nodeId);
    if (type != nullptr) {
        // Literal receivers (`"aab".repeat(...)`) dispatch by the primitive
        // base type — the literal tag carries the value, not the member
        // surface the table is keyed on.
        const Type effective = type->literalBaseType();
        StdMemberDoc doc;
        std::string label;
        std::vector<std::string> known;
        if (effective.kind == TypeKind::Class) {
            doc = stdInstanceMemberDoc(effective.name, member.property);
            label = effective.name + "." + member.property;
            known = stdInstanceMemberNames(effective.name);
        } else if (effective.kind == TypeKind::Object) {
            doc = networkObjectMemberDoc(effective.name, member.property);
            label = effective.name + "." + member.property;
            known = networkObjectMemberNames(effective.name);
        } else if (effective.kind == TypeKind::Array) {
            doc = stdArrayMemberDoc(member.property);
            label = "array." + member.property;
            known = stdArrayMemberNames();
        } else if (effective.kind == TypeKind::String) {
            doc = stdStringMemberDoc(member.property);
            label = "string." + member.property;
            known = stdStringMemberNames();
        }
        if (!doc.empty()) {
            answer.signature = doc.signature;
            answer.body = doc.body;
            return answer;
        }
        // The member exists but the tables do not document it: a visible gap,
        // never a silent blank.
        if (!label.empty() && contains(known, member.property)) {
            answer.body = missingDocText(label);
            return answer;
        }
    }

    // A std NAMESPACE receiver: `console.log`, `Math.abs`, `path.join`, ...
    if (receiver->kind != NodeKind::Identifier) return answer;
    const auto& id = static_cast<const Identifier&>(*receiver);
    if (!isStdNamespace(document, id.name)) return answer;
    const StdMemberDoc doc = stdNamespaceMemberDoc(id.name, member.property);
    if (!doc.empty()) {
        answer.signature = id.name + "." + doc.signature;
        answer.body = doc.body;
        return answer;
    }
    if (contains(stdNamespaceMemberNames(id.name), member.property)) {
        answer.body = missingDocText(id.name + "." + member.property);
    }
    return answer;
}

DocAnswer documentationAt(const AnalyzedDocument& document, const Node& node,
                           const std::string& name, const SymbolInfo* symbol) {
    DocAnswer answer;
    const DocComment* doc = declarationDoc(document, node);
    if (doc == nullptr && node.kind == NodeKind::MemberExpr) {
        const auto& member = static_cast<const MemberExpr&>(node);
        const DocAnswer std = stdMemberDocAt(document, member);
        if (!std.empty()) return std;
        const Type* type = member.object ? document.sema.typeOf(member.object->nodeId) : nullptr;
        const Node* declaration = documentedMember(document, member.object.get(), type,
                                                   member.property);
        if (declaration != nullptr) doc = declarationDoc(document, *declaration);
        if (doc != nullptr) answer.body = renderDocComment(*doc, &document);
        return answer;
    }
    const auto binding = document.sema.resolvedBindings.find(node.nodeId);
    const std::uint32_t id = binding != document.sema.resolvedBindings.end()
        ? binding->second : (symbol ? symbol->declNodeId : 0);
    if (doc == nullptr && id != 0) doc = bindingDoc(document, id, name);
    if (doc == nullptr && id == 0 && !document.sema.docs.empty()) {
        doc = memberDocByKey(document, node.nodeId);
    }
    if (doc == nullptr && id == 0 && !name.empty() && document.file) {
        doc = docCommentAt(document, name, node.span.begin.offset);
    }
    if (doc == nullptr && id == 0) doc = bindingDoc(document, id, name);
    if (doc != nullptr) answer.body = renderDocComment(*doc, &document);
    return answer;
}

}  // namespace cp3::cli
