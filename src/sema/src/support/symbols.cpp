// =============================================================================
// src/sema/src/support/symbols.cpp - publishing into the SemaResult side tables.
//
// Owns every write into `SemaResult` (cp3/analysis.hpp): `nodeTypes` via
// `setType` / `withType`, `SymbolInfo` via `publishSymbol`, `FunctionInfo` via
// `publishFunction`, and the inferred-return update in
// `updateFunctionReturnType`. Centralising the writes keeps the rest of the
// analyzer free of side-table bookkeeping (STYLE.md §8).
// =============================================================================
#include "detail/analyzer.h"

#include <cstdint>
#include <string>
#include <utility>

#include "detail/docs.h"

namespace cp3 {

void Analyzer::setType(const Node& n, const Type& t) {
    if (n.nodeId != 0) out_.nodeTypes[n.nodeId] = t;
}

Type Analyzer::withType(const Node& n, const Type& t) {
    setType(n, t);
    return t;
}

void Analyzer::publishSymbol(const Binding& b) {
    SymbolInfo si;
    si.name = b.name;
    si.type = b.type;
    si.isConst = b.isConst;
    si.isFunction = b.isFunction;
    si.declNodeId = b.declNodeId;
    si.span = b.span;
    out_.symbols[b.declNodeId] = std::move(si);
}

void Analyzer::publishInterfaceSymbol(InterfaceDeclaration& i) {
    if (i.nodeId == 0) return;
    Binding b;
    b.name = i.name;
    const auto it = typeNames_.find(i.name);
    b.type = it != typeNames_.end() ? it->second : Type::unknown();
    b.declaredType = b.type;
    b.isConst = true;
    b.isFunction = false;
    b.isVar = false;
    b.hoistedVar = false;
    b.isAmbient = false;
    b.publish = true;
    b.declNodeId = i.nodeId;
    b.span = i.span;
    publishSymbol(b);
}

void Analyzer::publishTypeAliasSymbol(TypeAliasDeclaration& t) {
    if (t.nodeId == 0 || t.name.empty()) return;
    Binding b;
    b.name = t.name;
    const auto it = typeNames_.find(t.name);
    b.type = it != typeNames_.end() ? it->second : Type::unknown();
    b.declaredType = b.type;
    b.isConst = true;
    b.isFunction = false;
    b.isVar = false;
    b.hoistedVar = false;
    b.isAmbient = false;
    b.publish = true;
    b.declNodeId = t.nodeId;
    b.span = t.span;
    publishSymbol(b);
}

void Analyzer::publishFunction(const FuncSig& sig, const std::string& name) {
    FunctionInfo fi;
    fi.name = name;
    fi.typeParams = sig.typeParams;
    fi.paramTypes = sig.params;
    fi.paramOptional = sig.optional;
    fi.hasRest = sig.rest;
    fi.returnType = sig.ret;
    fi.declNodeId = sig.declNodeId;
    out_.functions[sig.declNodeId] = std::move(fi);
}

void Analyzer::updateFunctionReturnType(std::uint32_t nodeId, const Type& ret) {
    if (nodeId == 0) return;
    auto fit = out_.functions.find(nodeId);
    if (fit != out_.functions.end()) fit->second.returnType = ret;
}

void Analyzer::publishDoc(std::uint32_t nodeId, const SourceSpan& declSpan) {
    if (nodeId == 0) return;
    if (!declSpan.valid() || declSpan.file == nullptr || docComments_ == nullptr) return;
    // A doc comment is documentation only: it is read, never reported on, and
    // it never influences what the program does.
    DocComment doc = readDocComment(declSpan, *docComments_);
    if (doc.empty()) return;
    out_.docs[nodeId] = std::move(doc);
}

}  // namespace cp3
