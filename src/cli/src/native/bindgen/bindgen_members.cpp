// =============================================================================
// src/cli/src/native/bindgen_members.cpp - pass 2: free functions and class
// members.
//
// OWNERSHIP: cli module (native-install). Part of native/bindgen_internal.hpp.
// =============================================================================
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "native/bindgen/macro_expression.hpp"
#include "cp3/host/native_types.hpp"
#include "native/bindgen/bindgen_callbacks.hpp"

namespace cp3::cli::native {

namespace {

bool isLengthName(std::string_view name) {
    return name == "size" || name == "length" || name == "capacity" ||
           name == "count" || name == "len" || name.ends_with("_size") ||
           name.ends_with("_length") || name.ends_with("_capacity") ||
           name.ends_with("_count");
}

std::string annotationGroup(const std::string& comment, std::string_view annotation) {
    const auto pos = comment.find(annotation);
    if (pos == std::string::npos) return {};
    const auto begin = comment.find_first_not_of(" \t", pos + annotation.size());
    if (begin == std::string::npos) return {};
    const auto end = comment.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", begin);
    return comment.substr(begin, end - begin);
}

std::span<const std::string> unparenthesized(std::span<const std::string> tokens) {
    while (tokens.size() >= 3 && tokens.front() == "(" && tokens.back() == ")") {
        int depth = 0;
        std::size_t end = 0;
        for (; end < tokens.size(); ++end) {
            if (tokens[end] == "(") ++depth;
            else if (tokens[end] == ")" && --depth == 0) break;
        }
        if (end + 1 != tokens.size()) break;
        tokens = tokens.subspan(1, tokens.size() - 2);
    }
    return tokens;
}

// An exact forwarding macro can use the already validated declaration of its
// target. Reject casts, repeated/reordered arguments and additional operands.
std::string_view forwardedFunction(std::span<const std::string> expression,
                                   std::span<const std::string> parameters) {
    expression = unparenthesized(expression);
    if (expression.size() < 3 || expression[1] != "(" || expression.back() != ")") return {};
    const auto arguments = expression.subspan(2, expression.size() - 3);
    std::size_t start = 0;
    for (std::size_t p = 0; p < parameters.size(); ++p) {
        std::size_t end = start;
        int depth = 0;
        for (; end < arguments.size(); ++end) {
            if (arguments[end] == "(") ++depth;
            else if (arguments[end] == ")") --depth;
            else if (arguments[end] == "," && depth == 0) break;
        }
        const auto arg = unparenthesized(arguments.subspan(start, end - start));
        if (arg.size() != 1 || arg.front() != parameters[p]) return {};
        if (p + 1 == parameters.size()) {
            if (end != arguments.size()) return {};
        } else if (end == arguments.size()) return {};
        start = end + 1;
    }
    if (parameters.empty() && !arguments.empty()) return {};
    return expression.front();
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
    rememberDeclaration(cursor, "function:" + qualifiedName(cursor));
    const auto usr = cursorUSR(cursor);
    if (!usr.empty() && !seenFunctions_.insert(usr).second) return;
    const std::string name = cursorSpelling(cursor);
    const std::string named = "function '" + qualifiedName(cursor) + "'";
    if (name.empty() || name.rfind("operator", 0) == 0) {
        rejectCursor(cursor, named,
                     name.empty() ? "unnamed function" :
                                    "operator overloading is not supported");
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
    fn.cppDeclaration = cursorDeclaration(cursor);
    fn.variadic = variadic;
    const std::string comment = cursorComment(cursor);
    constexpr std::string_view queuedMarker = "@cp3 queued_callback";
    const auto queued = comment.find(queuedMarker);
    if (queued != std::string::npos) {
        if (!collectQueuedCallback(cursor,
                std::string_view(comment).substr(queued + queuedMarker.size()), fn)) return;
    } else if (!collectSignature(cursor, fn)) {
        return;
    }
    // An isolated SDK can use a typed symbol lookup for ordinary C exports.
    // Restrict this to signatures that require neither a C++ header nor a bridge.
    if (queued == std::string::npos && !variadic && ns.empty() && fn.cppName == name &&
        (convention == CXCallingConv_C || convention == CXCallingConv_Default) &&
        lib_.clang_getCursorLinkage(cursor) == CXLinkage_External && fn.outputs.empty()) {
        const CXString mangling = lib_.clang_Cursor_getMangling(cursor);
        const char* symbol = lib_.clang_getCString(mangling);
        const bool plainSymbol = symbol && name == symbol;
        lib_.clang_disposeString(mangling);
        const auto spelling = [&](CXType type) {
            const auto value = typeSpelling(lib_.clang_getCanonicalType(type));
            for (std::string_view supported : {"void", "bool", "char", "signed char", "unsigned char",
                   "short", "unsigned short", "int", "unsigned int", "long", "unsigned long",
                   "long long", "unsigned long long", "float", "double", "long double",
                   "char *", "const char *"}) {
                if (value == supported) return value;
            }
            return std::string();
        };
        const auto count = lib_.clang_getNumArgTypes(signature);
        const auto result = spelling(lib_.clang_getResultType(signature));
        if (plainSymbol && count >= 0 && static_cast<std::size_t>(count) == fn.params.size() && !result.empty() &&
            (fn.returnType.isNative() || fn.returnType.isNumber() || fn.returnType.isBoolean() ||
             fn.returnType.isVoid() || fn.returnsCStr)) {
            std::string signatureText = result + " (*) (";
            for (int i = 0; i < count; ++i) {
                const auto actual = spelling(lib_.clang_getArgType(signature, i));
                const auto& param = fn.params[static_cast<std::size_t>(i)];
                if (actual.empty() || actual != param.cppType || param.cppArgCount != 1 || param.hasDefault ||
                    (param.kind != NativeParamKind::Value && param.kind != NativeParamKind::CStr)) {
                    signatureText.clear();
                    break;
                }
                if (i != 0) signatureText += ", ";
                signatureText += actual;
            }
            if (!signatureText.empty()) fn.cAbiType = signatureText + ")";
        }
    }
    const auto overload = std::find_if(module_.functions.begin(), module_.functions.end(),
        [&](const NativeFunction& other) { return other.cppName == fn.cppName; });
    if (overload != module_.functions.end()) {
        fn.name = overload->name;
        overload->overloads.push_back(std::move(fn));
        return;
    }
    if (dependencyPass_ || usedNames_.count(fn.name) != 0) {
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
    rememberDeclaration(cursor, "global:" + cpp);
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
                               mapped.type, lib_.clang_isConstQualifiedType(type) != 0,
                               cursorDeclaration(cursor)});
}

void Binder::collectTemplate(CXCursor cursor) {
    if (!inBoundHeader(cursor)) return;
    const std::string cpp = qualifiedName(cursor);
    rememberDeclaration(cursor, "function:" + cpp);
    const CXType signature = lib_.clang_getCursorType(cursor);
    const int count = lib_.clang_getNumArgTypes(signature);
    struct TemplateInfo {
        Binder* binder;
        std::vector<NativeTemplateParameter> parameters;
        bool valid = true;
    } info{this, {}};
    lib_.clang_visitChildren(cursor,
        [](CXCursor child, CXCursor, CXClientData data) {
            auto& info = *static_cast<TemplateInfo*>(data);
            auto& binder = *info.binder;
            switch (binder.lib_.clang_getCursorKind(child)) {
                case CXCursor_TemplateTypeParameter:
                case CXCursor_NonTypeTemplateParameter: {
                    const auto name = binder.cursorSpelling(child);
                    const auto declaration = binder.cursorDeclaration(child);
                    const bool value = binder.lib_.clang_getCursorKind(child) == CXCursor_NonTypeTemplateParameter;
                    const auto type = value ? binder.mapType(binder.lib_.clang_getCursorType(child), false).type : Type::unknown();
                    if (name.empty() || declaration.find("...") != std::string::npos ||
                        (value && !isNativeInteger(type))) info.valid = false;
                    else info.parameters.push_back({name, type});
                    break;
                }
                case CXCursor_TemplateTemplateParameter:
                    info.valid = false;
                    break;
                default:
                    break;
            }
            return CXChildVisit_Continue;
        }, &info);
    const auto overload = functionCounts_.find(cpp);
    if (!info.valid || info.parameters.empty() || count < 0 ||
        lib_.clang_isFunctionTypeVariadic(signature) ||
        (overload != functionCounts_.end() && overload->second > 1)) {
        rejectCursor(cursor, "function template '" + cpp + "'",
                     "expected non-overloaded type and integral value template parameters");
        return;
    }
    NativeFunction fn;
    fn.cppName = cpp;
    fn.cppDeclaration = cursorDeclaration(cursor);
    fn.functionTemplate = true;
    const auto mapValue = [&](CXType type) -> Type {
        auto spelling = typeSpelling(type);
        if (spelling.starts_with("const ")) spelling.erase(0, 6);
        if (spelling.ends_with(" &")) spelling.resize(spelling.size() - 2);
        for (const auto& parameter : info.parameters) {
            if (parameter.valueType.isUnknown() && parameter.name == spelling) {
                return Type::named(TypeKind::TypeParam, parameter.name);
            }
        }
        const auto value = mapType(type, false);
        if (value.ok && !value.returnsCStr && (value.type.isNative() || value.type.isNumber() ||
            value.type.isBoolean() || value.type.isString() || value.type.isVoid())) return value.type;
        return Type::error();
    };
    fn.returnType = mapValue(lib_.clang_getResultType(signature));
    if (fn.returnType.isError()) {
        rejectCursor(cursor, "function template '" + cpp + "'", "unsupported dependent return type");
        return;
    }
    for (int i = 0; i < count; ++i) {
        const auto type = mapValue(lib_.clang_getArgType(signature, i));
        if (type.isError() || type.isVoid()) {
            rejectCursor(cursor, "function template '" + cpp + "'",
                         "unsupported dependent parameter type");
            return;
        }
        NativeParam param;
        param.name = "arg" + std::to_string(i);
        param.type = type;
        fn.params.push_back(std::move(param));
    }
    // Keep the original one-type generic binding shape and inference behavior.
    if (info.parameters.size() == 1 && info.parameters.front().valueType.isUnknown() && count > 0 &&
        fn.returnType.kind == TypeKind::TypeParam && std::all_of(fn.params.begin(), fn.params.end(),
            [&](const NativeParam& param) { return param.type == fn.returnType; })) {
        fn.returnType.name = "T";
        for (auto& param : fn.params) param.type.name = "T";
    } else {
        fn.templateParameters = std::move(info.parameters);
    }
    if (std::any_of(module_.functions.begin(), module_.functions.end(),
                    [&](const auto& other) { return other.cppName == cpp; })) return;
    fn.name = uniqueName(cp3SafeIdent(cursorSpelling(cursor)), "function");
    module_.functions.push_back(std::move(fn));
}

void Binder::collectMacro(CXCursor cursor) {
    if (!inBoundHeader(cursor)) return;
    rememberDeclaration(cursor, "macro:" + cursorSpelling(cursor));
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
    if (spellings.empty()) return;
    const auto registerAlias = [&](std::string_view target, bool functionLike, std::size_t count) {
        const auto found = std::find_if(module_.functions.begin(), module_.functions.end(),
            [&](const auto& fn) { return fn.cppName == target && !fn.macroOperator; });
        if (found == module_.functions.end()) return false;
        if (functionLike && (found->params.size() != count || found->variadic || !found->outputs.empty() ||
            found->scalarOutput || found->handleOutputZeroSuccess || found->handleOutputVoid ||
            found->copiesByteResult || !found->pointerLengthType.empty() || !found->unionOutput.empty() ||
            !found->queuedCallbackStopCpp.empty() || !found->overloads.empty() ||
            std::any_of(found->params.begin(), found->params.end(), [](const auto& param) {
                return param.cppArgCount != 1 || param.hasDefault;
            }))) return false;
        if (std::any_of(module_.functions.begin(), module_.functions.end(), [&](const auto& fn) {
                return fn.name == spellings.front() || fn.cppName == spellings.front();
            })) return false;
        NativeFunction alias = *found;
        alias.name = uniqueName(cp3SafeIdent(spellings.front()), "macro");
        alias.cppDeclaration = cursorDeclaration(cursor);
        module_.functions.push_back(std::move(alias));
        return true;
    };
    if (!lib_.clang_Cursor_isMacroFunctionLike(cursor)) {
        if (spellings.size() < 2) return;
        std::size_t begin = 1;
        std::size_t end = spellings.size();
        while (end > begin + 2 && spellings[begin] == "(" && spellings[end - 1] == ")") {
            ++begin;
            --end;
        }
        const bool unarySign = end == begin + 2 && (spellings[begin] == "+" || spellings[begin] == "-");
        if (unarySign) ++begin;
        if (end != begin + 1) return;
        const auto& literal = spellings[begin];
        if (!unarySign && registerAlias(literal, false, 0)) return;
        Type type = Type::unknown();
        if (!unarySign && (literal == "true" || literal == "false")) type = Type::boolean();
        else if (!unarySign && literal.size() >= 2 && literal.front() == '"' && literal.back() == '"') type = Type::string();
        else if (!literal.empty() && (std::isdigit(static_cast<unsigned char>(literal.front())) || literal.front() == '.')) {
            std::string text = literal;
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            const bool hexadecimal = text.starts_with("0x");
            const bool binary = text.starts_with("0b");
            const bool floating = text.find('.') != std::string::npos ||
                (!hexadecimal && !binary && text.find('e') != std::string::npos) ||
                (hexadecimal && text.find('p') != std::string::npos);
            if (floating && !hexadecimal && !binary) {
                const bool narrow = text.ends_with('f');
                if (narrow) text.pop_back();
                double number;
                const auto result = std::from_chars(text.data(), text.data() + text.size(), number);
                if (result.ec == std::errc{} && result.ptr == text.data() + text.size()) {
                    type = narrow ? Type::native("f32") : Type::f64();
                }
            } else if (!floating) {
                const auto suffixStart = text.find_last_not_of("ul");
                if (suffixStart == std::string::npos) return;
                const auto suffix = text.substr(suffixStart + 1);
                text.resize(suffixStart + 1);
                if (suffix != "" && suffix != "u" && suffix != "l" && suffix != "ul" &&
                    suffix != "lu" && suffix != "ll" && suffix != "ull" && suffix != "llu") return;
                // Leading-zero integer constants are octal in C and C++.
                if (text.size() > 1 && text.front() == '0' && !hexadecimal && !binary) {
                    text.insert(1, "o");
                }
                bool negative = false;
                unsigned __int128 magnitude = 0;
                if (!parseExactIntegerLiteral(text, negative, magnitude) || negative || magnitude > UINT64_MAX) return;
                const bool unsignedValue = suffix.find('u') != std::string::npos;
                const bool longValue = suffix.find('l') != std::string::npos;
                const bool long64 = suffix.find("ll") != std::string::npos ||
                    (longValue && module_.target.find("windows") == std::string::npos &&
                     module_.target.find("mingw") == std::string::npos);
                if (!long64 && !unsignedValue && magnitude <= INT32_MAX) type = Type::native("i32");
                else if (!long64 && (unsignedValue || hexadecimal || binary || text.starts_with("0o")) &&
                         magnitude <= UINT32_MAX) type = Type::native("u32");
                else if (!unsignedValue && magnitude <= INT64_MAX) type = Type::native("i64");
                else if (unsignedValue || hexadecimal || binary || text.starts_with("0o")) type = Type::native("u64");
            }
        } else if (!unarySign) {
            const auto alias = std::find_if(module_.globals.begin(), module_.globals.end(), [&](const auto& global) {
                return global.macroConstant && global.cppName == literal;
            });
            if (alias != module_.globals.end()) type = alias->type;
        }
        if (type.isUnknown() || !emittedGlobals_.insert(spellings.front()).second) return;
        module_.globals.push_back({uniqueName(cp3SafeIdent(spellings.front()), "constant"), spellings.front(),
                                   type, true, cursorDeclaration(cursor), true});
        return;
    }
    if (spellings.size() < 4 || spellings[1] != "(") return;
    std::vector<std::string> parameters;
    std::size_t position = 2;
    if (spellings[position] == ")") ++position;
    else while (position + 1 < spellings.size()) {
        const auto& name = spellings[position++];
        const auto identifier = [](unsigned char c) { return std::isalpha(c) || c == '_'; };
        if (name.empty() || !identifier(name.front()) ||
            !std::all_of(name.begin(), name.end(), [&](unsigned char c) {
                return identifier(c) || std::isdigit(c);
            }) || std::find(parameters.begin(), parameters.end(), name) != parameters.end()) return;
        parameters.push_back(name);
        const auto& separator = spellings[position++];
        if (separator == ")") break;
        if (separator != ",") return;
    }
    if (spellings[position - 1] != ")" || position >= spellings.size()) return;
    const auto expression = std::span<const std::string>(spellings).subspan(position);
    if (const auto target = forwardedFunction(expression, parameters); !target.empty()) {
        if (registerAlias(target, true, parameters.size())) return;
    }
    if (parameters.empty()) return;
    ScalarMacroExpression parsed(expression, parameters);
    if (!parsed.valid()) return;
    NativeFunction fn;
    fn.cppName = spellings.front();
    fn.cppDeclaration = cursorDeclaration(cursor);
    if (std::any_of(module_.functions.begin(), module_.functions.end(),
                    [&](const auto& other) { return other.cppName == fn.cppName; })) return;
    fn.name = uniqueName(cp3SafeIdent(fn.cppName), "macro");
    const bool integerOnly = std::any_of(expression.begin(), expression.end(), [](const auto& token) {
        return token == "&" || token == "|" || token == "^" || token == "~" ||
               token == "<<" || token == ">>" || token == "%";
    });
    fn.macroOperator = parsed.supportsStrings() ? '+' : integerOnly ? 'i' : 'e';
    fn.returnType = Type::named(TypeKind::TypeParam, "T");
    for (const auto& name : parameters) {
        NativeParam param;
        param.name = cp3SafeIdent(name);
        param.type = fn.returnType;
        fn.params.push_back(std::move(param));
    }
    module_.functions.push_back(std::move(fn));
}

void Binder::collectClassMembers(ClassDecl& decl) {
    const CXCursor cursor = decl.cursor;
    struct MemberContext {
        Binder* binder;
        ClassDecl* decl;
        std::unordered_set<std::string> seen;
    };
    MemberContext context{this, &decl, {}};
    lib_.clang_visitChildren(
        cursor,
        [](CXCursor child, CXCursor, CXClientData data) {
            auto* member = static_cast<MemberContext*>(data);
            const CXCursorKind kind =
                member->binder->lib_.clang_getCursorKind(child);
            if (kind == CXCursor_FieldDecl) {
                member->binder->collectField(*member->decl, child);
            } else if (kind == CXCursor_Constructor || kind == CXCursor_CXXMethod ||
                       kind == CXCursor_ConversionFunction) {
                const auto usr = member->binder->cursorUSR(child);
                if (!usr.empty() && !member->seen.insert(usr).second) return CXChildVisit_Continue;
                if (kind == CXCursor_Constructor) member->binder->collectConstructor(*member->decl, child);
                else member->binder->collectMethod(*member->decl, child);
            }
            return CXChildVisit_Continue;
        },
        &context);
}

void Binder::collectConstructor(ClassDecl& decl, CXCursor cursor) {
    if (!decl.canOwn || decl.model.plainRecord || lib_.clang_CXXRecord_isAbstract(decl.cursor) ||
        lib_.clang_getCXXAccessSpecifier(cursor) != CX_CXXPublic || lib_.clang_Cursor_isVariadic(cursor) ||
        lib_.clang_CXXConstructor_isCopyConstructor(cursor) || lib_.clang_CXXConstructor_isMoveConstructor(cursor) ||
        (lib_.clang_CXXMethod_isDeleted && lib_.clang_CXXMethod_isDeleted(cursor))) return;
    NativeFunction constructor;
    constructor.name = decl.model.name;
    constructor.cppName = decl.model.cppQualified;
    constructor.cppDeclaration = cursorDeclaration(cursor);
    if (!collectSignature(cursor, constructor)) return;
    if (constructor.params.size() != static_cast<std::size_t>(
            lib_.clang_getNumArgTypes(lib_.clang_getCursorType(cursor)))) return;
    constructor.returnType = nativeClassType(module_.id, decl.model.cppQualified);
    decl.model.constructors.push_back(std::move(constructor));
}

bool Binder::hasDefaultArgument(CXCursor cursor) const {
    if (lib_.clang_Cursor_isNull(cursor)) return false;
    CXToken* tokens = nullptr;
    unsigned count = 0;
    lib_.clang_tokenize(translationUnit_, lib_.clang_getCursorExtent(cursor), &tokens, &count);
    bool found = false;
    for (unsigned i = 0; i < count && !found; ++i) {
        const CXString spelling = lib_.clang_getTokenSpelling(translationUnit_, tokens[i]);
        const char* text = lib_.clang_getCString(spelling);
        found = text && text[0] == '=' && text[1] == '\0';
        lib_.clang_disposeString(spelling);
    }
    if (tokens) lib_.clang_disposeTokens(translationUnit_, tokens, count);
    return found;
}

void Binder::collectField(ClassDecl& decl, CXCursor cursor) {
    const CX_CXXAccessSpecifier access =
        lib_.clang_getCXXAccessSpecifier(cursor);
    if (access != CX_CXXPublic && access != CX_CXXInvalidAccessSpecifier) return;
    const std::string name = cursorSpelling(cursor);
    std::size_t arrayLength = 0;
    const MappedType mapped = mapField(cursor, lib_.clang_getCursorType(decl.cursor), arrayLength);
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
    field.cppDeclaration = cursorDeclaration(cursor);
    field.arrayLength = arrayLength;
    decl.model.fields.push_back(std::move(field));
}

void Binder::collectMethod(ClassDecl& decl, CXCursor cursor) {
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
    if (lib_.clang_CXXMethod_isDeleted && lib_.clang_CXXMethod_isDeleted(cursor)) return;
    if (lib_.clang_Cursor_isVariadic(cursor)) {
        rejectCursor(cursor, "method '" + decl.model.cppQualified + "::" + name + "'",
                     "variadic methods are not supported");
        return;
    }
    NativeFunction fn;
    fn.name = cp3SafeIdent(name);
    fn.cppName = name;
    fn.cppDeclaration = cursorDeclaration(cursor);
    fn.isStatic = lib_.clang_CXXMethod_isStatic(cursor) != 0;
    fn.isConst = lib_.clang_CXXMethod_isConst(cursor) != 0;
    if (!collectSignature(cursor, fn)) return;
    const auto overload = std::find_if(decl.model.methods.begin(), decl.model.methods.end(),
        [&](const NativeFunction& other) { return other.name == fn.name && other.isStatic == fn.isStatic; });
    if (overload != decl.model.methods.end()) {
        overload->overloads.push_back(std::move(fn));
        return;
    }
    decl.model.methods.push_back(std::move(fn));
}

bool Binder::collectSignature(CXCursor cursor, NativeFunction& out) {
    const CXType resultType = lib_.clang_getCursorResultType(cursor);
    MappedType ret = mapType(resultType, false);
    if (lib_.clang_getCursorKind(cursor) == CXCursor_Constructor) {
        ret.ok = true;
        ret.type = Type::voidType();
    }
    const std::string comment = cursorComment(cursor);
    const bool synchronous = comment.find("@cp3 synchronous_callback") != std::string::npos;
    const bool retainCallback = comment.find("@cp3 retain_callback") != std::string::npos;
    const bool releaseCallback = comment.find("@cp3 release_callback") != std::string::npos;
    const bool taggedUnion = comment.find("@cp3 tagged_union") != std::string::npos;
    const bool byteBuffer = comment.find("@cp3 byte_buffer") != std::string::npos;
    const bool handleOutput = comment.find("@cp3 handle_output_zero_success") != std::string::npos;
    const bool handleOutputVoid = comment.find("@cp3 handle_output_void") != std::string::npos;
    const bool scalarOutput = comment.find("@cp3 scalar_output_zero_success") != std::string::npos;
    const bool copyBytes = comment.find("@cp3 copy_buffer") != std::string::npos;
    const bool pointerLength = comment.find("@cp3 pointer_length") != std::string::npos;
    const bool bufferRecord = comment.find("@cp3 buffer_record") != std::string::npos;
    const bool retainBuffer = comment.find("@cp3 retain_buffer") != std::string::npos;
    const bool releaseBuffer = comment.find("@cp3 release_buffer") != std::string::npos;
    bool hasVoidBuffer = false;
    bool hasBufferRecord = false;
    const CXType canonicalResult = lib_.clang_getCanonicalType(resultType);
    const bool intStatus = canonicalResult.kind == CXType_Int && ret.type.isNative() &&
                           ret.type.name == "i32";
    if (copyBytes) {
        if (!isBytePointer(canonicalResult)) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "copy_buffer needs a returned byte pointer");
            return false;
        }
        out.returnType = Type::named(TypeKind::Class, "Buffer");
    } else if (!ret.ok || ret.rawPointer) {
        rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                     ret.ok ? "returned pointers are not supported"
                            : ret.reason);
        return false;
    } else {
        out.returnType = mappedTypeOf(ret);
        out.returnsCStr = ret.returnsCStr;
        out.returnsWideCStr = ret.returnsWideCStr;
        out.returnsReference = ret.returnsReference;
        out.returnsSmartPointer = ret.returnsSmartPointer;
    }

    const CXType signature = lib_.clang_getCursorType(cursor);
    const int count = lib_.clang_getNumArgTypes(signature);
    const auto argumentName = [&](int index) {
        const CXCursor argument = lib_.clang_Cursor_getArgument(cursor, index);
        return lib_.clang_Cursor_isNull(argument) ? std::string() : cursorSpelling(argument);
    };
    std::unordered_set<std::string> namedHandleOutputs;
    constexpr std::string_view handleStatusMarker = "@cp3 handle_output_status";
    if (comment.find(handleStatusMarker) != std::string::npos) {
        const auto name = annotationGroup(comment, handleStatusMarker);
        if (name.empty()) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "handle_output_status needs a named parameter");
            return false;
        }
        namedHandleOutputs.insert(name);
    }
    for (const auto& selection : request_.handleOutputs) {
        const auto split = selection.rfind(':');
        if (selection.substr(0, split) == out.cppName &&
            lib_.clang_getCursorKind(cursor) == CXCursor_FunctionDecl) {
            namedHandleOutputs.insert(selection.substr(split + 1));
        }
    }
    if (!namedHandleOutputs.empty()) {
        if (out.variadic || (!ret.type.isVoid() && !isNativeEnumType(ret.type) && !isNativeInteger(ret.type)) ||
            pointerLength || taggedUnion || bufferRecord || retainBuffer || releaseBuffer ||
            copyBytes || handleOutput || handleOutputVoid || scalarOutput) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "named outputs need a void return or an integer or enum status and no incompatible output annotation");
            return false;
        }
        std::unordered_set<std::string> fields{"status"};
        for (int i = 0; i < count; ++i) {
            const auto name = argumentName(i);
            if (!namedHandleOutputs.contains(name)) continue;
            const auto argument = lib_.clang_getCanonicalType(lib_.clang_getArgType(signature, i));
            const auto slot = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(argument));
            const auto value = mapType(slot, false);
            const auto field = cp3SafeIdent(name);
            const bool scalar = value.type.isNative() || value.type.isNumber() || value.type.isBoolean();
            if (argument.kind != CXType_Pointer ||
                lib_.clang_isConstQualifiedType(slot) || lib_.clang_isVolatileQualifiedType(slot) ||
                !value.ok || !(isNativeHandleType(value.type) || value.returnsCStr ||
                               isNativeFunctionPointerType(value.type) || scalar) ||
                !fields.insert(field).second) {
                rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                             "named outputs require distinct writable scalar, handle, text or callable slots");
                return false;
            }
            out.outputs.push_back({field, value.type, scalar ? value.cppType : typeSpelling(slot), static_cast<std::size_t>(i)});
            namedHandleOutputs.erase(name);
        }
        if (!namedHandleOutputs.empty()) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "handle_output_status parameter does not exist");
            return false;
        }
        out.preserveOutputStatus = !ret.type.isVoid();
    }
    if (out.outputs.empty() && !pointerLength && !taggedUnion && !bufferRecord && !retainBuffer && !releaseBuffer &&
        !copyBytes && !handleOutput && !handleOutputVoid && !out.variadic &&
        (ret.type.isVoid() || (scalarOutput && intStatus))) {
        std::vector<NativeOutput> outputs;
        std::unordered_set<std::string> names;
        for (int i = 0; i < count; ++i) {
            const auto name = argumentName(i);
            if (name != "out" && !name.starts_with("out_")) continue;
            const auto arg = lib_.clang_getCanonicalType(lib_.clang_getArgType(signature, i));
            if (arg.kind != CXType_Pointer) continue;
            const auto pointee = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(arg));
            if (lib_.clang_isConstQualifiedType(pointee) || lib_.clang_isVolatileQualifiedType(pointee)) continue;
            if (i + 1 < count && isLengthName(argumentName(i + 1)) &&
                isIntegral(lib_.clang_getArgType(signature, i + 1))) continue;
            const auto value = mapType(pointee, false);
            if (!value.ok || !(value.type.isNative() || value.type.isNumber() || value.type.isBoolean())) continue;
            auto field = name.size() > 4 ? cp3SafeIdent(name.substr(4)) : name;
            if (!names.insert(field).second) {
                rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'", "native outputs need distinct field names");
                return false;
            }
            outputs.push_back({std::move(field), value.type, value.cppType, static_cast<std::size_t>(i)});
        }
        if (outputs.size() > 1) {
            out.outputs = std::move(outputs);
            out.scalarOutputZeroSuccess = scalarOutput && intStatus;
        }
    }
    if (pointerLength) {
        const CXType lengthPointer = count > 0
            ? lib_.clang_getCanonicalType(lib_.clang_getArgType(signature, count - 1)) : CXType{};
        const CXType pointee = lib_.clang_getPointeeType(lengthPointer);
        if (copyBytes || !isNativePointerType(out.returnType) || lengthPointer.kind != CXType_Pointer ||
            !isIntegral(pointee) || lib_.clang_isConstQualifiedType(pointee) ||
            lib_.clang_isVolatileQualifiedType(pointee)) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "pointer_length needs an arithmetic pointer result and a final writable integer length pointer");
            return false;
        }
        out.pointerLengthType = typeSpelling(pointee);
        out.returnType = boundedNativePointerType(out.returnType);
    }
    if (retainBuffer || releaseBuffer) {
        const auto group = annotationGroup(comment, retainBuffer ? "@cp3 retain_buffer" : "@cp3 release_buffer");
        if (group.empty() || retainBuffer == releaseBuffer || out.variadic ||
            !ret.type.isVoid() || count != (retainBuffer ? 2 : 1) ||
            !isBytePointer(lib_.clang_getCanonicalType(lib_.clang_getArgType(signature, 0))) ||
            (retainBuffer && (!isLengthName(argumentName(1)) ||
                             !isIntegral(lib_.clang_getArgType(signature, 1))))) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "buffer retention needs a named group, void return, byte pointer, and a length only for retain");
            return false;
        }
        NativeParam param;
        const auto arg = argumentName(0);
        param.name = arg.empty() ? "buffer" : cp3SafeIdent(arg);
        param.type = Type::named(TypeKind::Class, "Buffer");
        param.cppPointer = typeSpelling(lib_.clang_getArgType(signature, 0));
        if (retainBuffer) param.cppLength = typeSpelling(lib_.clang_getArgType(signature, 1));
        out.params.push_back(std::move(param));
        out.bufferRetentionGroup = group;
        out.releasesBuffer = releaseBuffer;
        return true;
    }
    for (int i = 0; i < count; ++i) {
        if (pointerLength && i + 1 == count) continue;
        if (std::any_of(out.outputs.begin(), out.outputs.end(), [&](const NativeOutput& output) {
                return output.cppIndex == static_cast<std::size_t>(i);
            })) continue;
        const CXType type = lib_.clang_getArgType(signature, i);
        NativeParam param;
        const std::string argName = argumentName(i);
        param.name =
            argName.empty() ? "arg" + std::to_string(i) : cp3SafeIdent(argName);
        param.cppType = typeSpelling(type);
        const CXType canonical = lib_.clang_getCanonicalType(type);
        if (!request_.pointerArguments.empty() &&
            lib_.clang_getCursorKind(cursor) == CXCursor_FunctionDecl &&
            std::find(request_.pointerArguments.begin(), request_.pointerArguments.end(),
                      out.cppName + ":" + argName) != request_.pointerArguments.end()) {
            const auto slot = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(canonical));
            const auto pointee = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(slot));
            if (canonical.kind != CXType_Pointer || slot.kind != CXType_Pointer ||
                pointee.kind != CXType_Void || lib_.clang_isConstQualifiedType(slot) ||
                lib_.clang_isVolatileQualifiedType(slot) || lib_.clang_isConstQualifiedType(pointee) ||
                lib_.clang_isVolatileQualifiedType(pointee)) {
                rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                             "pointer-args requires a void ** parameter");
                return false;
            }
            param.kind = NativeParamKind::PointerArguments;
            param.type = Type::array(Type::unknown());
            out.params.push_back(std::move(param));
            continue;
        }
        const bool finalOutput = i + 1 == count && canonical.kind == CXType_Pointer &&
                                 (argName == "out" || argName.starts_with("out_"));
        if (copyBytes && i + 1 == count && canonical.kind == CXType_Pointer) {
            const CXType length = lib_.clang_getPointeeType(type.kind == CXType_Pointer ? type : canonical);
            const std::string spelling = typeSpelling(length);
            if (spelling == "size_t" || spelling == "std::size_t") {
                out.copiesByteResult = true;
                continue;
            }
        }
        if (finalOutput && ((handleOutput && intStatus) ||
                            (handleOutputVoid && ret.type.kind == TypeKind::Void))) {
            const CXType slot = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(canonical));
            if (slot.kind == CXType_Pointer && !lib_.clang_isConstQualifiedType(slot)) {
                const MappedType handle = mapPointer(slot, false);
                if (handle.ok && isNativeHandleType(handle.type)) {
                    out.returnType = handle.type;
                    out.handleOutputZeroSuccess = handleOutput;
                    out.handleOutputVoid = handleOutputVoid;
                    continue;
                }
            }
        }
        if (finalOutput && (ret.type.kind == TypeKind::Void || (scalarOutput && intStatus))) {
            const CXType target = lib_.clang_getPointeeType(type.kind == CXType_Pointer ? type : canonical);
            const auto value = mapType(target, false);
            if (!lib_.clang_isConstQualifiedType(lib_.clang_getCanonicalType(target)) &&
                value.ok && (value.type.isNative() || value.type.isNumber() ||
                             value.type.kind == TypeKind::Boolean)) {
                out.returnType = value.type;
                out.scalarOutput = true;
                out.scalarOutputType = value.cppType;
                out.scalarOutputZeroSuccess = scalarOutput;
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
        if (bufferRecord && canonical.kind == CXType_Pointer &&
            collectBufferRecord(canonical, param)) {
            hasBufferRecord = true;
            out.params.push_back(std::move(param));
            continue;
        }
        const auto declared = lib_.clang_getCursorType(lib_.clang_Cursor_getArgument(cursor, i));
        const auto declaredCanonical = lib_.clang_getCanonicalType(declared);
        const bool declaredArray = declaredCanonical.kind == CXType_ConstantArray ||
                                   declaredCanonical.kind == CXType_IncompleteArray ||
                                   declaredCanonical.kind == CXType_VariableArray;
        MappedType mapped = mapType(declaredArray ? declared : type, true);
        if (mapped.arrayParameter) {
            param.kind = mapped.kind;
            param.type = mapped.type;
            param.cppType = mapped.cppType;
            param.cppPointer = mapped.cppPointer;
            param.arrayParameter = true;
            param.arrayLength = mapped.arrayLength;
            out.params.push_back(std::move(param));
            continue;
        }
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
        if (!mapped.ok) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "parameter " + std::to_string(i) + ": " + mapped.reason);
            return false;
        }
        if (mapped.rawPointer) {
            if (i + 1 >= count ||
                !isIntegral(lib_.clang_getArgType(signature, i + 1)) ||
                ((mapped.kind == NativeParamKind::MutableInt32Array ||
                  (mapped.kind == NativeParamKind::NumberArray &&
                   !lib_.clang_isConstQualifiedType(lib_.clang_getCanonicalType(
                       lib_.clang_getPointeeType(canonical))))) && !hasNamedLength)) {
                const auto pointer = mapPointer(canonical, false);
                if (!isNativePointerType(pointer.type)) {
                    rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                                 "parameter " + std::to_string(i) +
                                     ": pointer parameter is not followed by a supported length");
                    return false;
                }
                param.type = pointer.type;
                out.params.push_back(std::move(param));
                continue;
            }
            const bool bytes = mapped.kind == NativeParamKind::ByteBuffer ||
                               mapped.kind == NativeParamKind::MutableByteBuffer;
            param.kind = mapped.kind;
            param.type = bytes ? Type::named(TypeKind::Class, "Buffer")
                               : Type::array(mapped.type);
            param.cppPointer = mapped.cppPointer;
            param.cppArgCount = 2;
            param.cppLength = typeSpelling(lib_.clang_getArgType(signature, i + 1));
            out.params.push_back(std::move(param));
            ++i;
            continue;
        }
        param.kind = mapped.kind;
        param.type = mapped.type;
        param.cppPointer = mapped.cppPointer;
        if (mapped.kind == NativeParamKind::FileHandle &&
            (comment.find("@cp3 consume_file") != std::string::npos || out.cppName == "fclose")) {
            param.consumesFile = true;
        }
        if (mapped.kind == NativeParamKind::CStr || mapped.kind == NativeParamKind::CppSequence) {
            param.cppType = mapped.cppType;
        }
        if ((param.kind == NativeParamKind::Value || param.kind == NativeParamKind::CppReference) &&
            (isNativeClassType(param.type) || isNativeRecordType(param.type))) {
            param.implicitFrom = convertingObjectTypes(type);
        }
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
    if ((handleOutputVoid && !out.handleOutputVoid) ||
        (scalarOutput && !out.scalarOutputZeroSuccess) ||
        (copyBytes && !out.copiesByteResult)) {
        rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                     "output annotation requires a matching final output pointer and return type");
        return false;
    }
    if (bufferRecord && (!hasBufferRecord || (canonicalResult.kind == CXType_Pointer && !copyBytes))) {
        rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                     "buffer_record needs a C record with byte data and size fields and no borrowed pointer result");
        return false;
    }
    const bool callbacks = std::any_of(out.params.begin(), out.params.end(),
        [](const NativeParam& param) {
            return param.kind == NativeParamKind::Callback && !isNativeFunctionPointerType(param.type);
        });
    if (retainCallback || releaseCallback) {
        const auto group = annotationGroup(comment, retainCallback ? "@cp3 retain_callback" : "@cp3 release_callback");
        if (group.empty() || retainCallback == releaseCallback || synchronous || out.variadic ||
            !ret.type.isVoid() || (retainCallback ? !callbacks : count != 0) ||
            lib_.clang_getCursorKind(cursor) != CXCursor_FunctionDecl) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "callback retention needs a named group, void registration, and void release()");
            return false;
        }
        out.callbackRetentionGroup = group;
        out.releasesCallbacks = releaseCallback;
    }
    if (callbacks && !synchronous) {
        if (!out.outputs.empty() || out.scalarOutput || out.handleOutputVoid ||
            out.handleOutputZeroSuccess || out.copiesByteResult || !out.pointerLengthType.empty() ||
            !out.unionOutput.empty()) {
            rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'",
                         "retained callbacks with hidden output slots need a native adapter");
            return false;
        }
        out.manualCallbacks = !retainCallback;
    }
    if (out.params.size() == static_cast<std::size_t>(count) && !out.variadic) {
        for (int i = count - 1; i >= 0; --i) {
            if (!hasDefaultArgument(lib_.clang_Cursor_getArgument(cursor, i))) break;
            out.params[static_cast<std::size_t>(i)].hasDefault = true;
        }
    }
    return true;
}

bool Binder::isBytePointer(CXType pointer) const {
    if (pointer.kind != CXType_Pointer) return false;
    const auto pointee = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(pointer));
    return pointee.kind == CXType_UChar || pointee.kind == CXType_SChar ||
           pointee.kind == CXType_Char_U || pointee.kind == CXType_Char_S ||
           pointee.kind == CXType_Void;
}

bool Binder::collectBufferRecord(CXType pointer, NativeParam& param) {
    const CXType record = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(pointer));
    if (record.kind != CXType_Record) return false;
    const CXCursor decl = lib_.clang_getTypeDeclaration(record);
    if (lib_.clang_getCursorKind(decl) != CXCursor_StructDecl) return false;
    const std::string cpp = qualifiedName(decl);
    if (cpp.empty()) return false;
    struct Fields {
        Binder& binder;
        std::vector<NativeField> values;
        std::string sizeType;
        bool hasData = false;
        bool valid = true;
    } fields{*this, {}, {}, false, true};
    lib_.clang_visitChildren(decl, [](CXCursor child, CXCursor, CXClientData ctx) {
        auto& fields = *static_cast<Fields*>(ctx);
        const auto& binder = fields.binder;
        const auto kind = binder.lib_.clang_getCursorKind(child);
        if (kind != CXCursor_FieldDecl) {
            if (kind != CXCursor_UnexposedAttr && kind != CXCursor_PackedAttr) fields.valid = false;
            return CXChildVisit_Continue;
        }
        const std::string name = binder.cursorSpelling(child);
        const CXType type = binder.lib_.clang_getCursorType(child);
        const CXType canonical = binder.lib_.clang_getCanonicalType(type);
        const auto access = binder.lib_.clang_getCXXAccessSpecifier(child);
        if (name.empty() || binder.lib_.clang_Cursor_isBitField(child) ||
            binder.lib_.clang_isConstQualifiedType(canonical) ||
            (access != CX_CXXPublic && access != CX_CXXInvalidAccessSpecifier)) {
            fields.valid = false;
        } else if (name == "size") {
            const std::string cppType = binder.typeSpelling(type);
            if (cppType != "size_t" && cppType != "std::size_t") fields.valid = false;
            else fields.sizeType = "std::size_t";
        } else if (name == "data") {
            if (!binder.isBytePointer(canonical)) {
                fields.valid = false;
            } else {
                fields.hasData = true;
                fields.values.push_back({name, name, Type::named(TypeKind::Class, "Buffer"),
                                         binder.typeSpelling(type)});
            }
        } else {
            const auto value = binder.mapType(type, false);
            if (value.ok && (value.type.isNative() || value.type.isNumber() ||
                            value.type.kind == TypeKind::Boolean)) {
                fields.values.push_back({cp3SafeIdent(name), name, value.type, value.cppType});
            } else {
                fields.valid = false;
            }
        }
        return CXChildVisit_Continue;
    }, &fields);
    if (!fields.valid || !fields.hasData || fields.sizeType.empty()) return false;
    param.kind = NativeParamKind::BufferRecord;
    param.type = Type::unknown();
    param.recordType = cpp;
    param.cppLength = std::move(fields.sizeType);
    param.recordFields = std::move(fields.values);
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
            if (name.empty() || !isNativeTaggedUnionMember(type)) {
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
    if (!fields.valid || fields.values.size() < 2 || fields.values.size() != tags.size() ||
        values.values.size() != tags.size()) return false;
    std::vector<NativeUnionCase> cases;
    std::vector<Type> alternatives;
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
        if (field.tag.empty() || std::any_of(cases.begin(), cases.end(), [&](const auto& previous) {
                return previous.tag == field.tag;
            })) return false;
        alternatives.push_back(field.type);
        cases.push_back(std::move(field));
    }
    Type type = Type::unionOf(std::move(alternatives));
    if (!type.isUnion()) return false;
    fn.returnType = std::move(type);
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
