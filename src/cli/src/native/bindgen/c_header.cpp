// CP3 calls a C library from a C++ translation unit. When that unit cannot
// include the original headers, preserve the C ABI for a restricted set of
// external prototypes instead of trying to translate the headers' contents.
#include "native/bindgen/bindgen.hpp"

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace cp3::cli::native {
namespace {

std::string readClangString(const LibClang& lib, CXString value) {
    const char* chars = lib.clang_getCString(value);
    std::string text = chars == nullptr ? "" : chars;
    lib.clang_disposeString(value);
    return text;
}

class HeaderTranslationUnit {
public:
    explicit HeaderTranslationUnit(const LibClang& lib)
        : lib_(lib), index_(lib.clang_createIndex(0, 0)) {}
    ~HeaderTranslationUnit() {
        if (unit_ != nullptr) lib_.clang_disposeTranslationUnit(unit_);
        if (index_ != nullptr) lib_.clang_disposeIndex(index_);
    }
    HeaderTranslationUnit(const HeaderTranslationUnit&) = delete;
    HeaderTranslationUnit& operator=(const HeaderTranslationUnit&) = delete;

    bool parse(const BindRequest& request, const std::string& source, bool cpp) {
        if (index_ == nullptr) return false;
        const std::string filename = request.moduleId + (cpp ? "-headers.cpp" : "-headers.c");
        CXUnsavedFile file{filename.c_str(), source.c_str(),
                           static_cast<unsigned long>(source.size())};
        std::vector<std::string> options{"-x", cpp ? "c++" : "c",
                                        cpp ? "-std=c++20" : "-std=gnu11"};
        options.insert(options.end(), request.clangArgs.begin(), request.clangArgs.end());
        for (const auto& dir : request.includeDirs) options.push_back("-I" + dir);
        for (const auto& define : request.defines) options.push_back("-D" + define);
        std::vector<const char*> args;
        for (const auto& option : options) args.push_back(option.c_str());
        const auto rc = lib_.clang_parseTranslationUnit2(index_, filename.c_str(),
            args.data(), static_cast<int>(args.size()), &file, 1, CXTranslationUnit_None, &unit_);
        if (rc != CXError_Success || unit_ == nullptr) return false;
        for (unsigned i = 0; i < lib_.clang_getNumDiagnostics(unit_); ++i) {
            CXDiagnostic diagnostic = lib_.clang_getDiagnostic(unit_, i);
            const bool error = lib_.clang_getDiagnosticSeverity(diagnostic) >= CXDiagnostic_Error;
            lib_.clang_disposeDiagnostic(diagnostic);
            if (error) return false;
        }
        return true;
    }

    CXCursor root() const { return lib_.clang_getTranslationUnitCursor(unit_); }

private:
    const LibClang& lib_;
    CXIndex index_ = nullptr;
    CXTranslationUnit unit_ = nullptr;
};

std::string emitIncludes(const BindRequest& request) {
    std::string includes;
    for (auto header : request.headers) {
        std::replace(header.begin(), header.end(), '\\', '/');
        includes += "#include \"" + header + "\"\n";
    }
    return includes;
}

std::string cLinkage(const std::string& text) {
    return "extern \"C\" {\n" + text + "}\n";
}

const char* plainSpelling(CXTypeKind kind) {
    switch (kind) {
        case CXType_Void: return "void";
        case CXType_Bool: return "bool";
        case CXType_Char_S: case CXType_Char_U: return "char";
        case CXType_SChar: return "signed char";
        case CXType_UChar: return "unsigned char";
        case CXType_Short: return "short";
        case CXType_UShort: return "unsigned short";
        case CXType_Int: return "int";
        case CXType_UInt: return "unsigned int";
        case CXType_Long: return "long";
        case CXType_ULong: return "unsigned long";
        case CXType_LongLong: return "long long";
        case CXType_ULongLong: return "unsigned long long";
        case CXType_Float: return "float";
        case CXType_Double: return "double";
        case CXType_LongDouble: return "long double";
        default: return nullptr;
    }
}

struct Prototype {
    std::string declaration;
    std::vector<std::string> arguments;
    std::vector<CXType> argumentTypes;
    std::set<std::string> structTags;
    std::map<std::string, long long> sizes;
    int plainCharSigned = -1;
};

std::string abiType(const LibClang& lib, CXType type, Prototype& prototype,
                    bool pointee = false) {
    const CXType canonical = lib.clang_getCanonicalType(type);
    std::string spelling;
    if (canonical.kind == CXType_Pointer) {
        const auto nested = abiType(lib, lib.clang_getPointeeType(canonical), prototype, true);
        if (nested.empty()) return {};
        spelling = nested + "*";
        prototype.sizes["void*"] = lib.clang_Type_getSizeOf(canonical);
    } else if (canonical.kind == CXType_Record && pointee) {
        const CXCursor record = lib.clang_getTypeDeclaration(canonical);
        if (lib.clang_getCursorKind(record) != CXCursor_StructDecl) return {};
        const auto name = readClangString(lib, lib.clang_getCursorSpelling(record));
        if (name.empty()) return {};
        prototype.structTags.insert(name);
        spelling = "struct " + name;
    } else {
        const char* scalar = plainSpelling(canonical.kind);
        if (scalar == nullptr) return {};
        spelling = scalar;
        if (canonical.kind != CXType_Void) {
            const long long bytes = lib.clang_Type_getSizeOf(canonical);
            if (bytes <= 0) return {};
            prototype.sizes[scalar] = bytes;
        }
        if (canonical.kind == CXType_Char_S) prototype.plainCharSigned = 1;
        if (canonical.kind == CXType_Char_U) prototype.plainCharSigned = 0;
    }
    if (pointee && lib.clang_isConstQualifiedType(canonical)) spelling += " const";
    if (pointee && lib.clang_isVolatileQualifiedType(canonical)) spelling += " volatile";
    return spelling;
}

Prototype makePrototype(const LibClang& lib, CXCursor cursor, const std::string& name) {
    const CXType type = lib.clang_getCanonicalType(lib.clang_getCursorType(cursor));
    const auto convention = lib.clang_getFunctionTypeCallingConv(type);
    if (type.kind != CXType_FunctionProto ||
        (convention != CXCallingConv_C && convention != CXCallingConv_Default) ||
        lib.clang_getCursorLinkage(cursor) != CXLinkage_External ||
        lib.clang_Cursor_hasAttrs(cursor) || lib.clang_Cursor_isFunctionInlined(cursor)) return {};
    Prototype prototype;
    const auto result = abiType(lib, lib.clang_getResultType(type), prototype);
    if (result.empty()) return {};
    const int count = lib.clang_getNumArgTypes(type);
    if (count < 0 || (count == 0 && lib.clang_isFunctionTypeVariadic(type))) return {};
    std::string prototypeText = result + " " + name + "(";
    for (int i = 0; i < count; ++i) {
        const CXType argumentType = lib.clang_getArgType(type, i);
        std::string argument = abiType(lib, argumentType, prototype);
        if (argument.empty()) return {};
        if (i != 0) prototypeText += ", ";
        prototypeText += argument;
        prototype.arguments.push_back(std::move(argument));
        prototype.argumentTypes.push_back(argumentType);
    }
    if (lib.clang_isFunctionTypeVariadic(type)) prototypeText += ", ...";
    prototype.declaration = prototypeText + ");\n";
    return prototype;
}

std::map<std::string, Prototype> extractPrototypes(
    const LibClang& lib, CXCursor root, const std::set<std::string>& wanted) {
    struct Visitor {
        const LibClang& lib;
        const std::set<std::string>& wanted;
        std::map<std::string, Prototype> prototypes;
        std::set<std::string> conflicts;
    } visitor{lib, wanted, {}, {}};
    lib.clang_visitChildren(root, [](CXCursor child, CXCursor, CXClientData data) {
        auto& state = *static_cast<Visitor*>(data);
        if (state.lib.clang_getCursorKind(child) != CXCursor_FunctionDecl) return CXChildVisit_Continue;
        const auto name = readClangString(state.lib, state.lib.clang_getCursorSpelling(child));
        if (!state.wanted.contains(name)) return CXChildVisit_Continue;
        auto prototype = makePrototype(state.lib, child, name);
        if (prototype.declaration.empty()) {
            // ABI-affecting attributes may only be on one redeclaration.
            state.conflicts.insert(name);
            return CXChildVisit_Continue;
        }
        const auto existing = state.prototypes.find(name);
        if (existing == state.prototypes.end()) {
            state.prototypes.emplace(name, std::move(prototype));
        } else if (existing->second.declaration != prototype.declaration) {
            state.conflicts.insert(name);
        }
        return CXChildVisit_Continue;
    }, &visitor);
    for (const auto& name : visitor.conflicts) visitor.prototypes.erase(name);
    return std::move(visitor.prototypes);
}

bool prepareFacadeFunction(const LibClang& lib, const NativeModule& module,
                           NativeFunction& fn, const Prototype& prototype) {
    std::size_t index = 0;
    for (NativeParam& param : fn.params) {
        if (param.kind == NativeParamKind::BufferRecord || param.kind == NativeParamKind::RecordArray) return false;
        const std::size_t count = !fn.bufferRetentionGroup.empty() && !fn.releasesBuffer
                                      ? 2 : param.cppArgCount;
        if (index >= prototype.arguments.size() || count > prototype.arguments.size() - index) {
            return false;
        }
        // Clang's canonical spelling does not depend on typedefs declared in
        // the original C header. Keep the usual resolved conversion kinds.
        if (!param.cppLength.empty()) {
            if (count != 2) return false;
            param.cppLength = prototype.arguments[index + 1];
        }
        if (param.kind == NativeParamKind::RecordPointer) {
            const auto pointee = lib.clang_getPointeeType(
                lib.clang_getCanonicalType(prototype.argumentTypes[index]));
            std::string cpp = nativeTypeCpp(param.type.name, kNativeRecordTypePrefix);
            if (lib.clang_isConstQualifiedType(pointee)) cpp += " const";
            param.type = nativeHandleType(module.id, cpp);
            param.kind = NativeParamKind::Value;
            param.cppPointer.clear();
        } else if (!param.cppPointer.empty()) {
            param.cppPointer = prototype.arguments[index];
        }
        index += count;
    }
    return true;
}

}  // namespace

bool prepareCHeader(const LibClang& lib, const BindRequest& request, BindResult& result) {
    const std::string headers = emitIncludes(request);
    HeaderTranslationUnit cpp(lib);
    if (cpp.parse(request, cLinkage(headers), true)) return true;

    HeaderTranslationUnit c(lib);
    if (!c.parse(request, headers, false)) {
        result.error = "failed to recover the C prototypes for headers that cannot be included as C++";
        return false;
    }

    NativeModule& module = result.module;
    std::set<std::string> wanted;
    for (const auto& fn : module.functions) {
        if (!nativeHeaderOnly(module, fn.name)) wanted.insert(fn.cppName);
    }
    const auto prototypes = extractPrototypes(lib, c.root(), wanted);
    std::set<std::string> structTags;
    std::map<std::string, long long> sizes;
    int plainCharSigned = -1;
    std::string declarations;
    std::vector<NativeFunction> functions;
    for (NativeFunction& fn : module.functions) {
        // A C-only facade forwards the selected SDK prototypes, without
        // redeclaring the toolchain's C library and private dependencies.
        if (nativeHeaderOnly(module, fn.name)) continue;
        const auto prototype = prototypes.find(fn.cppName);
        if (fn.macroOperator || prototype == prototypes.end() ||
            !prepareFacadeFunction(lib, module, fn, prototype->second)) {
            module.rejected.push_back("function '" + fn.cppName +
                "': C-only headers support external scalar/pointer prototypes without ABI attributes");
            continue;
        }
        const Prototype& parsed = prototype->second;
        declarations += parsed.declaration;
        structTags.insert(parsed.structTags.begin(), parsed.structTags.end());
        sizes.insert(parsed.sizes.begin(), parsed.sizes.end());
        if (parsed.plainCharSigned != -1) plainCharSigned = parsed.plainCharSigned;
        functions.push_back(std::move(fn));
    }
    if (functions.empty()) {
        result.error = "C-only headers have no portable external prototypes; provide a C++-compatible SDK facade";
        for (const std::string& rejection : module.rejected) result.error += "\n" + rejection;
        return false;
    }
    module.functions = std::move(functions);
    std::erase_if(module.classes, [&](const NativeBoundClass& record) {
        return !structTags.contains(record.cppQualified);
    });
    for (auto& record : module.classes) {
        record.plainRecord = false;
        record.fields.clear();
        record.methods.clear();
    }
    module.enums.clear();
    module.globals.clear();

    std::string facade = "#pragma once\n";
    for (const auto& [type, size] : sizes) {
        facade += "static_assert(sizeof(" + type + ") == " + std::to_string(size) +
                  ", \"C header target data model mismatch\");\n";
    }
    if (plainCharSigned != -1) {
        facade += "static_assert((char(-1) < 0) == " + std::to_string(plainCharSigned) +
                  ", \"C header target char signedness mismatch\");\n";
    }
    std::string forwards;
    for (const auto& tag : structTags) forwards += "struct " + tag + ";\n";
    facade += cLinkage(forwards + declarations);

    HeaderTranslationUnit portable(lib);
    if (!portable.parse(request, facade, true)) {
        result.error = "could not express the C declarations as a portable C++ facade; provide an explicit adapter";
        return false;
    }
    result.portableHeader = std::move(facade);
    return true;
}

}  // namespace cp3::cli::native
