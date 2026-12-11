// =============================================================================
// src/cli/src/native/bindgen_members.cpp - pass 2: free functions and class
// members.
//
// OWNERSHIP: cli module (native-install). Part of native/bindgen_internal.hpp.
// =============================================================================
#include <algorithm>
#include <cctype>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "native/bindgen/bindgen_internal.hpp"

namespace cp3::cli::native {

namespace {

bool isLengthName(std::string_view name) {
    return name == "size" || name == "length" || name == "capacity" ||
           name == "count" || name == "len" || name.ends_with("_size") ||
           name.ends_with("_length") || name.ends_with("_capacity") ||
           name.ends_with("_count");
}

}  // namespace

// -----------------------------------------------------------------------------
// Pass 2: definitions
// -----------------------------------------------------------------------------
void Binder::collectDefinitions(CXCursor cursor,
                                const std::vector<std::string>& ns) {
    const CXCursorKind kind = lib_.clang_getCursorKind(cursor);
    if (kind == CXCursor_Namespace || kind == CXCursor_LinkageSpec ||
        kind == CXCursor_UnexposedDecl) {
        std::vector<std::string> nested = ns;
        const std::string name = cursorSpelling(cursor);
        if (kind == CXCursor_Namespace && !name.empty()) nested.push_back(name);
        std::pair<Binder*, const std::vector<std::string>*> context{this,
                                                                    &nested};
        lib_.clang_visitChildren(
            cursor,
            [](CXCursor child, CXCursor, CXClientData data) {
                auto* pair =
                    static_cast<std::pair<Binder*, const std::vector<std::string>*>*>(
                        data);
                pair->first->collectDefinitions(child, *pair->second);
                return CXChildVisit_Continue;
            },
            &context);
        return;
    }
    if (kind == CXCursor_FunctionDecl) collectFunction(cursor, ns);
    else if (kind == CXCursor_VarDecl) collectGlobal(cursor);
    else if (kind == CXCursor_FunctionTemplate) collectTemplate(cursor);
}

void Binder::collectFunction(CXCursor cursor,
                             const std::vector<std::string>& ns) {
    if (!inBoundHeader(cursor)) return;
    const std::string name = cursorSpelling(cursor);
    const std::string named = "function '" + qualifiedName(cursor) + "'";
    if (name.empty() || name.rfind("operator", 0) == 0) {
        rejectCursor(cursor, named,
                     name.empty() ? "unnamed function" :
                                    "operator overloading is not supported");
        return;
    }
    const auto count = functionCounts_.find(qualifiedName(cursor));
    if (count != functionCounts_.end() && count->second > 1) {
        rejectCursor(cursor, named,
                     "overload sets are not supported in beta one");
        return;
    }
    const bool variadic = lib_.clang_Cursor_isVariadic(cursor) != 0;
    const CXType signature = lib_.clang_getCursorType(cursor);
    const auto convention = lib_.clang_getFunctionTypeCallingConv(signature);
    if (variadic && (lib_.clang_getNumArgTypes(signature) < 1 ||
                     (convention != CXCallingConv_C && convention != CXCallingConv_Default))) {
        rejectCursor(cursor, named,
                     "variadic functions need a fixed prefix and the C calling convention");
        return;
    }
    NativeFunction fn;
    fn.name = cp3SafeIdent(name);
    fn.cppName = qualifiedName(cursor);
    fn.variadic = variadic;
    if (!collectSignature(cursor, fn)) return;
    if (usedNames_.count(fn.name) != 0) {
        std::string flattened;
        for (const std::string& part : ns) flattened += part + "_";
        fn.name = uniqueName(flattened + cp3SafeIdent(name), "function");
    } else {
        usedNames_.insert(fn.name);
    }
    module_.functions.push_back(std::move(fn));
}

void Binder::collectGlobal(CXCursor cursor) {
    if (!inBoundHeader(cursor) || lib_.clang_getCursorLinkage(cursor) != CXLinkage_External) return;
    const std::string cpp = qualifiedName(cursor);
    if (cpp.empty() || !emittedGlobals_.insert(cpp).second) return;
    const CXType type = lib_.clang_getCanonicalType(lib_.clang_getCursorType(cursor));
    const MappedType mapped = mapType(type, false);
    if (!mapped.ok || !(mapped.type.isNative() || mapped.type.isNumber() ||
                        mapped.type.kind == TypeKind::Boolean)) return;
    std::string name;
    bool upper = false;
    for (const char c : cursorSpelling(cursor)) {
        if (c == '_' && !name.empty()) {
            upper = true;
            continue;
        }
        name += upper ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        upper = false;
    }
    module_.globals.push_back({uniqueName(cp3SafeIdent(name), "global"), cpp,
                               mapped.type, lib_.clang_isConstQualifiedType(type) != 0});
}

void Binder::collectTemplate(CXCursor cursor) {
    if (!inBoundHeader(cursor)) return;
    const std::string cpp = qualifiedName(cursor);
    const CXType signature = lib_.clang_getCursorType(cursor);
    const int count = lib_.clang_getNumArgTypes(signature);
    struct TemplateInfo {
        Binder* binder;
        std::string parameter;
        int parameterCount = 0;
        bool valid = true;
    } info{this, {}};
    lib_.clang_visitChildren(cursor,
        [](CXCursor child, CXCursor, CXClientData data) {
            auto& info = *static_cast<TemplateInfo*>(data);
            auto& binder = *info.binder;
            switch (binder.lib_.clang_getCursorKind(child)) {
                case CXCursor_TemplateTypeParameter:
                    info.parameter = binder.cursorSpelling(child);
                    ++info.parameterCount;
                    break;
                case CXCursor_NonTypeTemplateParameter:
                case CXCursor_TemplateTemplateParameter:
                    info.valid = false;
                    break;
                default:
                    break;
            }
            return CXChildVisit_Continue;
        }, &info);
    const auto overload = functionCounts_.find(cpp);
    if (!info.valid || info.parameterCount != 1 || info.parameter.empty() || count < 1 ||
        lib_.clang_isFunctionTypeVariadic(signature) ||
        (overload != functionCounts_.end() && overload->second > 1) ||
        typeSpelling(lib_.clang_getResultType(signature)) != info.parameter) {
        rejectCursor(cursor, "function template '" + cpp + "'",
                     "expected one deduced type shared by all arguments and the result");
        return;
    }
    NativeFunction fn;
    fn.cppName = cpp;
    fn.functionTemplate = true;
    fn.returnType = Type::named(TypeKind::TypeParam, "T");
    for (int i = 0; i < count; ++i) {
        if (typeSpelling(lib_.clang_getArgType(signature, i)) != info.parameter) {
            rejectCursor(cursor, "function template '" + cpp + "'",
                         "every argument must have the same template type");
            return;
        }
        NativeParam param;
        param.name = "arg" + std::to_string(i);
        param.type = fn.returnType;
        fn.params.push_back(std::move(param));
    }
    if (std::any_of(module_.functions.begin(), module_.functions.end(),
                    [&](const auto& other) { return other.cppName == cpp; })) return;
    fn.name = uniqueName(cp3SafeIdent(cursorSpelling(cursor)), "function");
    module_.functions.push_back(std::move(fn));
}

void Binder::collectMacro(CXCursor cursor) {
    if (!inBoundHeader(cursor) || !lib_.clang_Cursor_isMacroFunctionLike(cursor)) return;
    CXToken* tokens = nullptr;
    unsigned int count = 0;
    lib_.clang_tokenize(translationUnit_, lib_.clang_getCursorExtent(cursor), &tokens, &count);
    std::vector<std::string> spellings;
    for (unsigned int i = 0; i < count; ++i) {
        const CXString value = lib_.clang_getTokenSpelling(translationUnit_, tokens[i]);
        const char* text = lib_.clang_getCString(value);
        if (text != nullptr) spellings.emplace_back(text);
        lib_.clang_disposeString(value);
    }
    if (tokens != nullptr) lib_.clang_disposeTokens(translationUnit_, tokens, count);
    if (spellings.size() < 9 || spellings[1] != "(" || spellings[3] != "," ||
        spellings[5] != ")" || spellings[2] == spellings[4]) return;
    const auto outer = std::span(spellings).subspan(6);
    if (outer.size() != 9 || outer[0] != "(" || outer[1] != "(" ||
        outer[2] != spellings[2] || outer[3] != ")" || outer[5] != "(" ||
        outer[6] != spellings[4] || outer[7] != ")" || outer[8] != ")" ||
        outer[4].size() != 1 || std::string_view("+-*/").find(outer[4][0]) == std::string_view::npos) return;
    NativeFunction fn;
    fn.cppName = spellings.front();
    if (std::any_of(module_.functions.begin(), module_.functions.end(),
                    [&](const auto& other) { return other.cppName == fn.cppName; })) return;
    std::string name = fn.cppName;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    fn.name = uniqueName(cp3SafeIdent(name), "macro");
    fn.macroOperator = outer[4][0];
    fn.returnType = Type::named(TypeKind::TypeParam, "T");
    for (const auto index : {2, 4}) {
        NativeParam param;
        param.name = cp3SafeIdent(spellings[index]);
        param.type = fn.returnType;
        fn.params.push_back(std::move(param));
    }
    module_.functions.push_back(std::move(fn));
}

void Binder::collectClassMembers(ClassDecl& decl) {
    const CXCursor cursor = decl.cursor;
    struct CountContext {
        Binder* binder;
        std::unordered_map<std::string, int>* counts;
        std::unordered_set<std::string>* seen;
    };
    std::unordered_map<std::string, int> overloads;
    std::unordered_set<std::string> seen;
    CountContext counting{this, &overloads, &seen};
    lib_.clang_visitChildren(
        cursor,
        [](CXCursor child, CXCursor, CXClientData data) {
            auto* context = static_cast<CountContext*>(data);
            const CXCursorKind kind =
                context->binder->lib_.clang_getCursorKind(child);
            if (kind != CXCursor_CXXMethod &&
                kind != CXCursor_ConversionFunction) {
                return CXChildVisit_Continue;
            }
            if (!context->seen->insert(context->binder->cursorUSR(child)).second) {
                return CXChildVisit_Continue;
            }
            ++(*context->counts)[context->binder->cursorSpelling(child)];
            return CXChildVisit_Continue;
        },
        &counting);

    struct MemberContext {
        Binder* binder;
        ClassDecl* decl;
        std::unordered_map<std::string, int>* counts;
    };
    MemberContext context{this, &decl, &overloads};
    lib_.clang_visitChildren(
        cursor,
        [](CXCursor child, CXCursor, CXClientData data) {
            auto* member = static_cast<MemberContext*>(data);
            const CXCursorKind kind =
                member->binder->lib_.clang_getCursorKind(child);
            if (kind == CXCursor_FieldDecl) {
                member->binder->collectField(*member->decl, child);
            } else if (kind == CXCursor_CXXMethod ||
                       kind == CXCursor_ConversionFunction) {
                const std::string name =
                    member->binder->cursorSpelling(child);
                member->binder->collectMethod(*member->decl, child,
                                              (*member->counts)[name]);
            }
            return CXChildVisit_Continue;
        },
        &context);
}

void Binder::collectField(ClassDecl& decl, CXCursor cursor) {
    const CX_CXXAccessSpecifier access =
        lib_.clang_getCXXAccessSpecifier(cursor);
    if (access != CX_CXXPublic && access != CX_CXXInvalidAccessSpecifier) return;
    const std::string name = cursorSpelling(cursor);
    const MappedType mapped = mapType(lib_.clang_getCursorType(cursor), false);
    if (!mapped.ok || mapped.rawPointer) {
        rejectCursor(cursor, "field '" + decl.model.cppQualified + "::" + name + "'",
                     mapped.ok ? "raw pointer fields are not supported"
                               : mapped.reason);
        return;
    }
    NativeField field;
    field.name = cp3SafeIdent(name);
    field.cppName = name;
    field.type = mapped.type;
    field.cppType = mapped.cppType;
    decl.model.fields.push_back(std::move(field));
}

void Binder::collectMethod(ClassDecl& decl, CXCursor cursor, int overloads) {
    const CXCursorKind kind = lib_.clang_getCursorKind(cursor);
    const std::string name = cursorSpelling(cursor);
    if (kind == CXCursor_CXXMethod && (name.empty() ||
        name.rfind("operator", 0) == 0)) {
        rejectCursor(cursor, "method '" + decl.model.cppQualified + "::" + name + "'",
                     "operator overloading is not supported");
        return;
    }
    if (kind != CXCursor_CXXMethod) {
        if (kind == CXCursor_ConversionFunction) {
            rejectCursor(cursor,
                         "conversion operator in '" + decl.model.cppQualified + "'",
                         "operator overloading is not supported");
        }
        return;
    }
    const CX_CXXAccessSpecifier access =
        lib_.clang_getCXXAccessSpecifier(cursor);
    if (access != CX_CXXPublic && access != CX_CXXInvalidAccessSpecifier) return;
    if (overloads > 1) {
        rejectCursor(cursor, "method '" + decl.model.cppQualified + "::" + name + "'",
                     "overload sets are not supported in beta one");
        return;
    }
    if (lib_.clang_Cursor_isVariadic(cursor)) {
        rejectCursor(cursor, "method '" + decl.model.cppQualified + "::" + name + "'",
                     "variadic methods are not supported");
        return;
    }
    NativeFunction fn;
    fn.name = cp3SafeIdent(name);
    fn.cppName = name;
    fn.isStatic = lib_.clang_CXXMethod_isStatic(cursor) != 0;
    if (!collectSignature(cursor, fn)) return;
    if (decl.model.findMethod(fn.name) != nullptr) {
        rejectCursor(cursor, "method '" + decl.model.cppQualified + "::" + name + "'",
                     "overload sets are not supported in beta one");
        return;
    }
    decl.model.methods.push_back(std::move(fn));
}

bool Binder::collectSignature(CXCursor cursor, NativeFunction& out) {
    const CXType resultType = lib_.clang_getCursorResultType(cursor);
    const MappedType ret = mapType(resultType, false);
    const std::string comment = cursorComment(cursor);
    const bool synchronous = comment.find("@cp3 synchronous_callback") != std::string::npos;
    const bool taggedUnion = comment.find("@cp3 tagged_union") != std::string::npos;
    const bool byteBuffer = comment.find("@cp3 byte_buffer") != std::string::npos;
    const bool handleOutput = comment.find("@cp3 handle_output_zero_success") != std::string::npos;
    bool hasCallback = false;
    bool hasVoidBuffer = false;
    if (!ret.ok || ret.rawPointer) {
        rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                     ret.ok ? "returned pointers are not supported"
                            : ret.reason);
        return false;
    }
    out.returnType = mappedTypeOf(ret);
    out.returnsCStr = ret.returnsCStr;

    const CXType signature = lib_.clang_getCursorType(cursor);
    const int count = lib_.clang_getNumArgTypes(signature);
    const auto argumentName = [&](int index) {
        const CXCursor argument = lib_.clang_Cursor_getArgument(cursor, index);
        return lib_.clang_Cursor_isNull(argument) ? std::string() : cursorSpelling(argument);
    };
    for (int i = 0; i < count; ++i) {
        const CXType type = lib_.clang_getArgType(signature, i);
        NativeParam param;
        const std::string argName = argumentName(i);
        param.name =
            argName.empty() ? "arg" + std::to_string(i) : cp3SafeIdent(argName);
        param.cppType = typeSpelling(type);
        const CXType canonical = lib_.clang_getCanonicalType(type);
        const bool finalOutput = i + 1 == count && canonical.kind == CXType_Pointer &&
                                 (argName == "out" || argName.starts_with("out_"));
        if (handleOutput && finalOutput && ret.type.isNative() && ret.type.name == "i32" &&
            lib_.clang_getCanonicalType(resultType).kind == CXType_Int) {
            const CXType slot = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(canonical));
            if (slot.kind == CXType_Pointer && !lib_.clang_isConstQualifiedType(slot)) {
                const MappedType handle = mapPointer(slot, false);
                if (handle.ok && isNativeHandleType(handle.type)) {
                    out.returnType = handle.type;
                    out.handleOutputZeroSuccess = true;
                    continue;
                }
            }
        }
        if (ret.type.kind == TypeKind::Void && i + 1 == count &&
            (argName == "out" || argName.starts_with("out_")) &&
            canonical.kind == CXType_Pointer) {
            const CXType target = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(canonical));
            if (target.kind == CXType_Int && !lib_.clang_isConstQualifiedType(target)) {
                out.returnType = Type::native("i32");
                out.scalarOutput = true;
                continue;
            }
        }
        if (taggedUnion && i + 1 == count && canonical.kind == CXType_Pointer &&
            (argName == "out" || argName.starts_with("out_"))) {
            if (collectUnionOutput(canonical, resultType, out)) continue;
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "tagged union needs matching enum tags and scalar output fields");
            return false;
        }
        MappedType mapped = mapType(type, true);
        const bool hasNamedLength = i + 1 < count && isLengthName(argumentName(i + 1));
        if (byteBuffer && isNativeHandleType(mapped.type) &&
            canonical.kind == CXType_Pointer && hasNamedLength) {
            const CXType element = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(canonical));
            if (element.kind == CXType_Void) {
                if (hasVoidBuffer) {
                    rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                                 "byte_buffer only supports one void pointer and length pair");
                    return false;
                }
                mapped.rawPointer = true;
                mapped.kind = lib_.clang_isConstQualifiedType(element)
                                  ? NativeParamKind::ByteBuffer : NativeParamKind::MutableByteBuffer;
                mapped.cppPointer = param.cppType;
                hasVoidBuffer = true;
            }
        }
        if (!mapped.ok && synchronous && !hasCallback && canonical.kind == CXType_Pointer) {
            mapped = mapCallback(canonical);
            hasCallback = mapped.ok;
        }
        if (!mapped.ok) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "parameter " + std::to_string(i) + ": " + mapped.reason);
            return false;
        }
        if (mapped.rawPointer) {
            if (i + 1 >= count ||
                !isIntegral(lib_.clang_getArgType(signature, i + 1)) ||
                (mapped.kind == NativeParamKind::MutableInt32Array && !hasNamedLength)) {
                rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                             "parameter " + std::to_string(i) +
                                 ": pointer parameter is not followed by a supported length");
                return false;
            }
            const bool bytes = mapped.kind == NativeParamKind::ByteBuffer ||
                               mapped.kind == NativeParamKind::MutableByteBuffer;
            param.kind = mapped.kind;
            param.type = bytes ? Type::named(TypeKind::Class, "Buffer")
                               : Type::array(mapped.type);
            param.cppPointer = mapped.cppPointer;
            param.cppArgCount = 2;
            if (bytes || mapped.kind == NativeParamKind::MutableInt32Array) {
                param.cppLength = typeSpelling(lib_.clang_getArgType(signature, i + 1));
            }
            out.params.push_back(std::move(param));
            ++i;
            continue;
        }
        param.kind = mapped.kind;
        param.type = mapped.type;
        param.cppPointer = mapped.cppPointer;
        if (mapped.kind == NativeParamKind::CStr) param.cppType = mapped.cppType;
        out.params.push_back(std::move(param));
    }
    if (taggedUnion && out.unionOutput.empty()) {
        rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                     "tagged union needs a final writable union pointer named out");
        return false;
    }
    if (byteBuffer && !hasVoidBuffer) {
        rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                     "byte_buffer needs a void pointer followed by a named length or capacity");
        return false;
    }
    if (handleOutput && !out.handleOutputZeroSuccess) {
        rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                     "handle_output_zero_success needs int status and a final writable handle pointer named out");
        return false;
    }
    return true;
}

bool Binder::collectUnionOutput(CXType output, CXType result, NativeFunction& fn) {
    const CXType value = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(output));
    const CXType tag = lib_.clang_getCanonicalType(result);
    if (value.kind != CXType_Record || tag.kind != CXType_Enum ||
        lib_.clang_isConstQualifiedType(value)) return false;
    const CXCursor storage = lib_.clang_getTypeDeclaration(value);
    if (lib_.clang_getCursorKind(storage) != CXCursor_UnionDecl) return false;
    const auto cpp = qualifiedName(storage);
    const auto tagName = qualifiedName(lib_.clang_getTypeDeclaration(tag));
    const auto en = enumIndex_.find(tagName);
    if (cpp.empty() || en == enumIndex_.end()) return false;

    struct Fields {
        Binder* binder;
        std::vector<NativeUnionCase> values;
        bool valid = true;
    } fields{this, {}};
    lib_.clang_visitChildren(storage,
        [](CXCursor child, CXCursor, CXClientData data) {
            if (static_cast<Fields*>(data)->binder->lib_.clang_getCursorKind(child) !=
                CXCursor_FieldDecl) return CXChildVisit_Continue;
            auto& fields = *static_cast<Fields*>(data);
            auto& binder = *fields.binder;
            const auto type = binder.mapType(binder.lib_.clang_getCursorType(child), false).type;
            const auto name = binder.cursorSpelling(child);
            if (name.empty() || !(type.isNumber() || (type.isNative() && type.name == "i32"))) {
                fields.valid = false;
            } else {
                fields.values.push_back({{}, name, type});
            }
            return CXChildVisit_Continue;
        }, &fields);
    const auto& decl = enums_[en->second];
    const auto& tags = decl.model.members;
    struct TagValues {
        const LibClang* lib;
        std::unordered_set<long long> values;
    } values{&lib_, {}};
    lib_.clang_visitChildren(decl.cursor, [](CXCursor child, CXCursor, CXClientData data) {
        auto& tags = *static_cast<TagValues*>(data);
        if (tags.lib->clang_getCursorKind(child) == CXCursor_EnumConstantDecl) {
            tags.values.insert(tags.lib->clang_getEnumConstantDeclValue(child));
        }
        return CXChildVisit_Continue;
    }, &values);
    if (values.values.size() != 2) return false;
    if (!fields.valid || fields.values.size() != 2 || tags.size() != 2 ||
        fields.values[0].type.kind == fields.values[1].type.kind) return false;
    std::vector<NativeUnionCase> cases;
    for (auto field : fields.values) {
        std::string suffix = field.field;
        std::transform(suffix.begin(), suffix.end(), suffix.begin(), [](unsigned char c) {
            return static_cast<char>(std::toupper(c));
        });
        for (const auto& member : tags) {
            if (member.cppName == suffix || member.cppName.ends_with("_" + suffix)) {
                if (!field.tag.empty()) return false;
                field.tag = tagName + "::" + member.cppName;
            }
        }
        if (field.tag.empty() || (!cases.empty() && cases.front().tag == field.tag)) return false;
        cases.push_back(std::move(field));
    }
    fn.returnType = Type::unionOf({Type::native("i32"), Type::number()});
    fn.unionOutput = cpp;
    fn.unionCases = std::move(cases);
    return true;
}

std::string Binder::cursorComment(CXCursor cursor) const {
    const CXString comment = lib_.clang_Cursor_getRawCommentText(cursor);
    const char* text = lib_.clang_getCString(comment);
    std::string out = text == nullptr ? "" : text;
    lib_.clang_disposeString(comment);
    return out;
}

std::string Binder::typeSpelling(CXType type) const {
    CXString text = lib_.clang_getTypeSpelling(type);
    const char* c = lib_.clang_getCString(text);
    std::string out = c == nullptr ? std::string() : std::string(c);
    lib_.clang_disposeString(text);
    return out;
}

}  // namespace cp3::cli::native
