// =============================================================================
// src/codegen/src/emit/native_call.cpp - the native interop lowering.
//
// OWNERSHIP: codegen module. Lowers `alias.f(...)` (an `import native "id" as
// alias` call) into the real C++ call the binding recorded: the `cppName` of
// the function, one C++ argument per recorded parameter (a buffer or number
// array parameter expands to a pointer and a length, per the recorded
// `cppArgCount`), and the `returnsCStr` mapping of a `const char*` result.
//
// The binding's headers are included by the generated .cpp
// (support/module_writer.cpp); the include roots, defines and libraries come
// from the build integration (src/cli/src/commands/build_native.cpp).
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_bindings.hpp"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"

namespace cp3 {

using namespace detail;

namespace {

// Does the recorded C++ parameter type take a `const char*`? A `const char*`
// parameter takes a cp3 string's C string view; a `const std::string&` takes
// the string itself.
bool takesCharPointer(const std::string& cppType) {
    return cppType.find("char*") != std::string::npos;
}

// Is this parameter read twice (a pointer and its length)? Then its argument
// must be evaluated once.
bool readTwice(const NativeParam& param) {
    if (param.cppArgCount < 2) return false;
    return param.kind == NativeParamKind::ByteBuffer ||
           param.kind == NativeParamKind::MutableByteBuffer ||
           param.kind == NativeParamKind::NumberArray ||
           param.kind == NativeParamKind::MutableInt32Array;
}

// The member of one binding's enum, or "" when the binding does not carry the
// enum or the member.
std::string nativeEnumMemberOf(const NativeModule& module, const Type& receiver,
                                const std::string& property) {
    for (const NativeEnum& en : module.enums) {
        const Type type = nativeEnumType(module.id, en.cppQualified);
        if (type.name != receiver.name) continue;
        for (const NativeEnumMember& member : en.members) {
            if (member.name == property) {
                return en.cppQualified + "::" + member.cppName;
            }
        }
    }
    return std::string();
}

// A native enum's C++ member spelling (`demo::Color::Red`), or "" when the
// receiver is not a native enum or the member is unknown.
std::string nativeEnumMemberText(const std::vector<NativeBinding>& bindings,
                                 const Type& receiver,
                                 const std::string& property) {
    if (!isNativeEnumType(receiver)) return std::string();
    for (const NativeBinding& binding : bindings) {
        const std::string member = nativeEnumMemberOf(binding.module, receiver,
                                                       property);
        if (!member.empty()) return member;
    }
    return std::string();
}

}  // namespace

// The native bindings this unit imports, keyed by their local alias, plus the
// headers the generated .cpp must include.
void Generator::collectNativeImports(const Program& program) {
    for (const auto& stmtPtr : program.body) {
        if (!stmtPtr || stmtPtr->kind != NodeKind::ImportDeclaration) continue;
        const auto& imp = static_cast<const ImportDeclaration&>(*stmtPtr);
        if (imp.kind != ImportKind::Native) continue;
        for (const NativeBinding& binding : options_.nativeBindings) {
            if (binding.id != imp.source) continue;
            collectNativeBinding(binding, imp);
        }
    }
}

// One imported binding: the alias map, the headers and the enums.
void Generator::collectNativeBinding(const NativeBinding& binding,
                                      const ImportDeclaration& imp) {
    // The alias is the one this unit wrote: two units may import the same
    // binding under different names.
    const std::string alias = imp.alias.empty() ? imp.source : imp.alias;
    nativeAliases_[alias] = &binding.module;
    for (const std::string& header : binding.module.headers) {
        std::string include = "#include \"" + header + "\"\n";
        if (binding.module.cHeaders) {
            include = "extern \"C\" {\n" + include + "}\n";
        }
        if (std::find(nativeHeaders_.begin(), nativeHeaders_.end(), include) ==
            nativeHeaders_.end()) {
            nativeHeaders_.push_back(std::move(include));
        }
    }
    collectNativeEnums(binding.module);
}

// The binding's enums join the enum table, so an enum value formats and
// prints like a cp3 `enum` member. The C++ enum class itself comes from the
// native library, so nothing is emitted for it.
void Generator::collectNativeEnums(const NativeModule& module) {
    for (const NativeEnum& en : module.enums) {
        EnumCppInfo info;
        info.name = nativeEnumType(module.id, en.cppQualified).name;
        info.cpp = en.cppQualified;
        for (std::size_t i = 0; i < en.members.size(); ++i) {
            EnumCppMember member;
            member.name = en.members[i].name;
            member.text = en.members[i].cppName;
            member.value = static_cast<long long>(i);
            info.members.push_back(std::move(member));
        }
        enums_.emplace(info.name, std::move(info));
    }
}

// The name of the temporary a twice-read argument is bound to.
std::string Generator::nativeTempName(std::size_t index) {
    return "cp3_native_arg" + std::to_string(index);
}

// The cp3 spelling of a native result: a number result is a double, and a
// `const char*` result is the empty string for a null pointer.
std::string Generator::nativeResultText(const NativeFunction& fn,
                                         const std::string& call) {
    if (isNativeRecordType(fn.returnType)) {
        return "::cp3::runtime::makeRef<::" +
            nativeTypeCpp(fn.returnType.name, kNativeRecordTypePrefix) + ">(" + call + ")";
    }
    if (fn.returnsCStr) return "::cp3::runtime::nativeString(" + call + ")";
    if (fn.returnType.isNumber()) return "static_cast<double>(" + call + ")";
    if (fn.returnType.isNative()) {
        return "static_cast<" + classify(fn.returnType).cpp + ">(" + call + ")";
    }
    return call;
}

// The call itself: the recorded C++ name, the recorded arguments, and the
// result mapping.
std::string Generator::emitNativeCall(const CallExpr& c, const MemberExpr& m) {
    if (!m.object) return {};
    const NativeModule* module = nullptr;
    const NativeFunction* fn = nullptr;
    bool method = false;
    if (m.object->kind == NodeKind::Identifier &&
        effectiveType(*m.object).name == "$ambient") {
        const auto& id = static_cast<const Identifier&>(*m.object);
        const auto found = nativeAliases_.find(id.name);
        if (found != nativeAliases_.end()) module = found->second;
    }
    if (module != nullptr) {
        fn = findNativeFunction(*module, m.property);
        if (fn == nullptr) {
            const auto* cls = findNativeClass(*module, m.property);
            if (cls == nullptr || !cls->plainRecord || c.arguments.size() != 1 ||
                c.arguments.front()->kind != NodeKind::ObjectLiteral) return {};
            const auto& literal = static_cast<const ObjectLiteral&>(*c.arguments.front());
            std::string body = "auto record = ::cp3::runtime::makeRef<::" +
                               cls->cppQualified + ">(); ";
            for (const auto& prop : literal.properties) {
                if (!prop || !prop->value) continue;
                const auto field = findNativeField(*module,
                    nativeRecordType(module->id, cls->cppQualified), nativePropertyName(*prop));
                if (!field) continue;
                const auto saved = expected_;
                expected_ = field->type;
                body += "record->" + field->cppName + " = " + expr(*prop->value) + "; ";
                expected_ = saved;
            }
            return "[&]() { " + body + "return record; }()";
        }
    } else {
        const Type receiver = effectiveType(*m.object);
        for (const NativeBinding& binding : options_.nativeBindings) {
            fn = findNativeMethod(binding.module, receiver, m.property);
            if (fn != nullptr) break;
        }
        if (fn == nullptr) {
            if (isNativeHandleType(receiver) && m.property == "isNull" && c.arguments.empty()) {
                return "(" + expr(*m.object) + " == nullptr)";
            }
            return {};
        }
        method = true;
    }

    if (isNativeClassType(fn->returnType) ||
        std::any_of(fn->params.begin(), fn->params.end(), [](const NativeParam& param) {
            return isNativeClassType(param.type);
        })) {
        reportUnsupported(c, diagcode::kTypeMismatch,
                          "native call '" + fn->name + "' uses a class without a CP3 value model");
        return "0.0";
    }

    const bool generic = fn->functionTemplate || fn->macroOperator;
    const Type concrete = generic ? effectiveType(c) : Type::unknown();
    const std::string concreteCpp = generic ? classify(concrete).cpp : std::string();
    std::string prologue;
    std::string callbackChecks;
    std::vector<std::string> args;
    for (std::size_t i = 0; i < fn->params.size(); ++i) {
        const NativeParam& param = fn->params[i];
        const Expr* arg = (method && i == 0) ? m.object.get()
            : i - static_cast<std::size_t>(method) < c.arguments.size()
                ? c.arguments[i - static_cast<std::size_t>(method)].get() : nullptr;
        if (arg == nullptr) return {};
        const auto saved = expected_;
        const Type actual = effectiveType(*arg);
        const bool int32View = param.kind == NativeParamKind::MutableInt32Array &&
                               actual.kind == TypeKind::Class && actual.name == "Int32Array";
        expected_ = generic ? concrete : int32View ? actual : param.type;
        std::string value = expr(*arg);
        expected_ = saved;
        if (fn->variadic) {
            const auto temp = nativeTempName(i) + "_value";
            prologue += "auto " + temp + " = " + value + "; ";
            value = temp;
        } else if (readTwice(param) && arg->kind != NodeKind::Identifier) {
            const auto temp = nativeTempName(i);
            prologue += "const auto& " + temp + " = " + value + "; ";
            value = temp;
        }
        if (generic) {
            const auto temp = nativeTempName(i);
            prologue += concreteCpp + " " + temp + " = " + value + "; ";
            args.push_back(temp);
            continue;
        }
        switch (param.kind) {
            case NativeParamKind::Callback: {
                const auto temp = nativeTempName(i);
                prologue += "::cp3::runtime::NativeCallback<" + param.cppPointer +
                            "> " + temp + "(" + value + "); ";
                callbackChecks += temp + ".rethrowIfFailed(); ";
                value = temp + ".pointer()";
                break;
            }
            case NativeParamKind::CStr:
                if (takesCharPointer(param.cppType)) value = "(" + value + ").c_str()";
                break;
            case NativeParamKind::ByteBuffer:
            case NativeParamKind::MutableByteBuffer: {
                const bool writable = param.kind == NativeParamKind::MutableByteBuffer;
                const std::string pointer = param.cppPointer.empty()
                    ? "const unsigned char*" : param.cppPointer;
                args.push_back("reinterpret_cast<" + pointer + ">((" + value +
                               (writable ? ").nativeWritableData())" : ").nativeReadData())"));
                value = "(" + value + ")" + (param.cppLength.empty() ? ".size()"
                    : ".nativeSize<" + param.cppLength + ">()");
                needsBuffer_ = true;
                break;
            }
            case NativeParamKind::NumberArray:
                args.push_back("(" + value + ")->data()");
                value = "(" + value + ")->size()";
                break;
            case NativeParamKind::MutableInt32Array: {
                std::string length;
                if (int32View) {
                    const auto temp = nativeTempName(i) + "_view";
                    prologue += "::cp3::runtime::NativeInt32Array " + temp + "(" + value + "); ";
                    args.push_back(temp + ".data()");
                    length = temp + ".size()";
                    needsTypedArray_ = true;
                } else {
                    args.push_back("(" + value + ")->data()");
                    length = "(" + value + ")->size()";
                }
                value = "::cp3::runtime::nativeLength<" + param.cppLength + ">(" + length + ")";
                break;
            }
            case NativeParamKind::RecordPointer:
                if (isNativeRecordType(effectiveType(*arg))) value = "(" + value + ").get()";
                break;
            default:
                if (isNativeRecordType(param.type)) value = "*(" + value + ")";
                break;
        }
        args.push_back(std::move(value));
    }
    if (fn->scalarOutput || fn->handleOutputZeroSuccess || !fn->unionOutput.empty()) {
        args.push_back("&cp3_native_out");
    }
    if (fn->variadic) {
        const std::size_t fixed = fn->params.size() - static_cast<std::size_t>(method);
        for (std::size_t i = fixed; i < c.arguments.size(); ++i) {
            const auto& arg = *c.arguments[i];
            const Type type = effectiveType(arg).literalBaseType();
            if (!isNativeVariadicArgument(type)) return {};
            if (type.kind == TypeKind::Null) {
                args.push_back("static_cast<void*>(nullptr)");
                continue;
            }
            const auto temp = nativeTempName(i) + "_extra";
            const std::string value = expr(arg);
            if (type.isString()) {
                prologue += "std::string " + temp + " = " + value + "; ";
                args.push_back(temp + ".c_str()");
            } else {
                prologue += "auto " + temp + " = " + value + "; ";
                // The generated C++ ellipsis performs the same default
                // argument promotions as C. Unwrap scoped native enums first.
                args.push_back(isNativeEnumType(type)
                    ? "static_cast<std::underlying_type_t<decltype(" + temp + ")>>(" + temp + ")"
                    : temp);
            }
        }
    }
    std::string qualified = fn->cppName;
    if (!fn->macroOperator && !qualified.starts_with("::")) qualified = "::" + qualified;
    if (fn->functionTemplate) qualified += "<" + concreteCpp + ">";
    const std::string call = qualified + "(" + joinStrings(args, ", ") + ")";
    if (generic) return "[&]() -> " + concreteCpp + " { " + prologue + "return " + call + "; }()";
    if (!fn->unionOutput.empty()) {
        needsUnion_ = true;
        const std::string resultType = classify(fn->returnType).cpp;
        std::string body = "::" + fn->unionOutput + " cp3_native_out{}; auto cp3_tag = " + call +
                           "; " + callbackChecks;
        for (const auto& match : fn->unionCases) {
            const std::string cppType = classify(match.type).cpp;
            body += "if (cp3_tag == ::" + match.tag + ") return " + resultType +
                    "(std::in_place_type<" + cppType + ">, cp3_native_out." + match.field + "); ";
        }
        body += "throw ::cp3::TypeError(\"unknown native union tag\"); ";
        return "[&]() -> " + resultType + " { " + prologue + body + "}()";
    }
    if (fn->scalarOutput) {
        return "[&]() { " + prologue + "int cp3_native_out{}; " + call +
               "; " + callbackChecks + "return static_cast<" + classify(fn->returnType).cpp +
               ">(cp3_native_out); }()";
    }
    if (fn->handleOutputZeroSuccess) {
        return "[&]() { " + prologue + classify(fn->returnType).cpp +
               " cp3_native_out = nullptr; const int cp3_status = " + call + "; " +
               callbackChecks +
               "if (cp3_status != 0) throw ::cp3::TypeError("
               "std::string(\"native output handle call failed with status \") + "
               "std::to_string(cp3_status)); return cp3_native_out; }()";
    }
    if (!callbackChecks.empty()) {
        if (fn->returnType.isVoid()) return "[&]() { " + prologue + call + "; " + callbackChecks + "}()";
        return "[&]() { " + prologue + "auto cp3_result = " + nativeResultText(*fn, call) +
               "; " + callbackChecks + "return cp3_result; }()";
    }
    if (prologue.empty()) return nativeResultText(*fn, call);
    return "[&]() { " + prologue + "return " + nativeResultText(*fn, call) + "; }()";
}

// A member read of a native binding: `dm.Color` is the enum's C++ name and
// `dm.Color.Red` its member.
const NativeGlobal* Generator::nativeGlobalFor(const MemberExpr& m) const {
    if (!m.object || m.object->kind != NodeKind::Identifier ||
        effectiveType(*m.object).name != "$ambient") return nullptr;
    const auto& id = static_cast<const Identifier&>(*m.object);
    const auto it = nativeAliases_.find(id.name);
    return it == nativeAliases_.end() ? nullptr : findNativeGlobal(*it->second, m.property);
}

std::string Generator::emitNativeMember(const MemberExpr& m) {
    if (!m.object) return std::string();
    if (const auto* global = nativeGlobalFor(m)) return "::" + global->cppName;
    const Type receiver = effectiveType(*m.object);
    if (isNativeRecordType(receiver)) {
        for (const NativeBinding& binding : options_.nativeBindings) {
            const auto* field = findNativeField(binding.module, receiver, m.property);
            if (field != nullptr) return "(" + expr(*m.object) + ")->" + field->cppName;
        }
        return {};
    }
    if (isNativeEnumType(receiver)) {
        return nativeEnumMemberText(options_.nativeBindings, receiver, m.property);
    }
    if (isNativeHandleType(receiver)) {
        reportUnsupported(m, diagcode::kTypeMismatch,
                          "native handle methods must be called on their receiver");
        return "0.0";
    }
    if (m.object->kind != NodeKind::Identifier) return std::string();
    const auto& id = static_cast<const Identifier&>(*m.object);
    const auto found = nativeAliases_.find(id.name);
    if (found == nativeAliases_.end()) return std::string();
    const NativeEnum* en = findNativeEnum(*found->second, m.property);
    if (en == nullptr) return std::string();
    return en->cppQualified;
}

}  // namespace cp3
