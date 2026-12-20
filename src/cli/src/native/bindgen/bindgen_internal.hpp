// =============================================================================
// src/cli/src/native/bindgen_internal.hpp - the binder's private model.
//
// OWNERSHIP: cli module (native-install). PRIVATE header.
//
// One `Binder` walks the libclang AST in two passes: declarations first (so a
// signature can name a class or enum declared later in the header), then the
// signatures and class members. Type mapping lives in bindgen_types.cpp.
// =============================================================================
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "clang-c/Index.h"

#include "cp3/host/native_bindings.hpp"
#include "native/bindgen/bindgen.hpp"
#include "native/libclang/libclang.hpp"

namespace cp3::cli::native {

struct ClassDecl {
    CXCursor cursor{};
    NativeBoundClass model;
    bool rejected = false;
    bool canOwn = false;
    bool arrayElement = false;
};

struct EnumDecl {
    CXCursor cursor{};
    NativeEnum model;
};

// A mapped C++ type. `rawPointer` marks a pointer that only becomes legal as
// the first half of a pointer+length parameter pair.
struct MappedType {
    bool ok = false;
    bool rawPointer = false;
    bool returnsCStr = false;
    bool returnsWideCStr = false;
    bool arrayParameter = false;
    std::size_t arrayLength = 0;
    bool returnsReference = false;
    bool returnsSmartPointer = false;
    Type type;
    NativeParamKind kind = NativeParamKind::Value;
    std::string cppType;
    std::string cppPointer;
    std::string reason;
};

class Binder {
public:
    Binder(const LibClang& lib, const BindRequest& request, NativeModule& module);

    bool run(std::string& error);

private:
    // One parse attempt in the chosen language (`-x c` or `-x c++`).
    bool parseOnce(bool cMode, std::string& error);
    void resetCollected();
    // Pass 1: names, class/enum declarations, bases.
    void collectDeclarations(CXCursor cursor, const std::vector<std::string>& ns);
    void collectClass(CXCursor cursor, const std::vector<std::string>& ns);
    void collectEnum(CXCursor cursor, const std::vector<std::string>& ns);
    void collectEnumMembers(CXCursor cursor, NativeEnum& model);
    // Pass 2: free functions and class members.
    void collectDefinitions(CXCursor cursor, const std::vector<std::string>& ns);
    void collectFunction(CXCursor cursor, const std::vector<std::string>& ns);
    void collectGlobal(CXCursor cursor);
    void collectTemplate(CXCursor cursor);
    void collectMacro(CXCursor cursor);
    bool collectUnionOutput(CXType output, CXType result, NativeFunction& fn);
    bool collectBufferRecord(CXType pointer, NativeParam& param);
    bool isBytePointer(CXType pointer) const;
    MappedType mapCallback(CXType type, bool adaptArguments = true) const;
    std::string cursorComment(CXCursor cursor) const;
    void collectClassMembers(ClassDecl& decl);
    void collectField(ClassDecl& decl, CXCursor cursor);
    MappedType mapField(CXCursor cursor, CXType parent, std::size_t& arrayLength) const;
    void collectMethod(ClassDecl& decl, CXCursor cursor);
    void collectConstructor(ClassDecl& decl, CXCursor cursor);
    bool hasDefaultArgument(CXCursor cursor) const;
    bool collectSignature(CXCursor cursor, NativeFunction& out);
    bool collectQueuedCallback(CXCursor cursor, std::string_view annotation, NativeFunction& fn);

    // Type mapping (bindgen_types.cpp).
    MappedType mapType(CXType type, bool parameter) const;
    MappedType mapPointer(CXType type, bool parameter) const;
    MappedType mapReference(CXType type, bool parameter) const;
    MappedType mapRecord(CXType type) const;
    MappedType mapBuiltin(CXType type) const;
    bool isIntegral(CXType type) const;
    std::string qualifiedName(CXCursor cursor) const;
    std::string typeSpelling(CXType type) const;
    std::string cursorSpelling(CXCursor cursor) const;
    std::string cursorDeclaration(CXCursor cursor) const;
    std::string cursorUSR(CXCursor cursor) const;
    std::string cursorFile(CXCursor cursor) const;
    bool inBoundHeader(CXCursor cursor) const;
    bool inPublicHeader(CXCursor cursor) const;
    void collectHeaderGraph(CXCursor root, const std::string& sourceName);
    void rememberDeclaration(CXCursor cursor, const std::string& key);
    void finishHeaderMembers();
    std::size_t headerNode(const std::string& file);
    std::size_t includeScope(std::size_t header);
    void addInclude(std::size_t parent, const std::string& spelling, std::size_t target);
    struct DeclarationSite {
        std::string file;
        std::string spelling;
        bool publicHeader = false;
    };
    bool isStdString(CXType type) const;
    std::vector<Type> convertingObjectTypes(CXType type) const;

    std::string uniqueName(const std::string& preferred, const std::string& kind);
    void noteSkipped();
    void reject(const std::string& text);
    void rejectCursor(CXCursor cursor, const std::string& kind,
                      const std::string& reason);

    const LibClang& lib_;
    const BindRequest& request_;
    NativeModule& module_;
    CXTranslationUnit translationUnit_ = nullptr;
    std::vector<ClassDecl> classes_;
    std::vector<EnumDecl> enums_;
    std::unordered_map<std::string, std::size_t> classIndex_;
    std::unordered_map<std::string, std::size_t> enumIndex_;
    std::unordered_map<std::string, int> functionCounts_;
    std::unordered_set<std::string> seenFunctions_;
    std::unordered_set<std::string> usedNames_;
    std::unordered_set<std::string> emittedGlobals_;
    std::unordered_set<std::string> rejectedCursors_;
    std::unordered_map<std::string, std::size_t> headerNodes_;
    std::unordered_map<std::string, std::vector<DeclarationSite>> declarationSites_;
    bool dependencyPass_ = false;
    // Candidate declarations pass 1 skipped because they live in a system
    // header or a transitive header outside the public roots. Reported as
    // one named summary entry at the end of `run`, never per declaration:
    // system headers alone would otherwise flood the rejected list.
    std::size_t skippedDeclarations_ = 0;
};

// Converts a mapped return/parameter type into the metadata type. Defined in
// bindgen_types.cpp; shared with the class-member pass.
Type mappedTypeOf(const MappedType& mapped);

// The cp3 spelling of a metadata type ("number[]", "Buffer", class name).
std::string cp3TypeText(const NativeModule& module, const Type& type);

// A C++ identifier made safe for the generated cp3 module: a C++ or cp3
// keyword gets a trailing underscore. The metadata keeps the real C++ name.
std::string cp3SafeIdent(const std::string& name);

}  // namespace cp3::cli::native
