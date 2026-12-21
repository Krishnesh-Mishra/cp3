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
#include <charconv>
#include <cstddef>
#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_bindings.hpp"
#include "cp3/host/native_types.hpp"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/family.h"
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
    if (param.cppArgCount < 2 && !param.arrayLength) return false;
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
    nativeAliases_[imp.nodeId] = &binding.module;
    if (!binding.module.isolatedRuntime.empty()) {
        const std::string include = "#include \"cp3/core/native_library.hpp\"\n";
        if (std::find(nativeHeaders_.begin(), nativeHeaders_.end(), include) == nativeHeaders_.end())
            nativeHeaders_.push_back(include);
        return;
    }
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
    if (fn.returnsReference) return "std::addressof(" + call + ")";
    if (fn.returnsSmartPointer) return classify(fn.returnType).cpp + "(" + call + ")";
    if (isNativeClassType(fn.returnType) || isNativeRecordType(fn.returnType)) {
        const auto prefix = isNativeRecordType(fn.returnType) ? kNativeRecordTypePrefix : kNativeClassTypePrefix;
        const auto cpp = nativeTypeCpp(fn.returnType.name, prefix);
        return "::cp3::runtime::makeNativeRef<::" + cpp +
               ">([&]() -> ::" + cpp + " { return " + call + "; })";
    }
    if (fn.returnsCStr) return "::cp3::runtime::nativeString(" + call + ")";
    if (fn.returnsWideCStr) {
        needsString_ = true;
        return "::cp3::runtime::strings::nativeWideString(" + call + ")";
    }
    if (fn.returnType.kind == TypeKind::Array && fn.returnType.parts.size() == 1) {
        return "::cp3::runtime::nativeSequenceResult<" + classify(fn.returnType.parts.front()).cpp +
               ">(" + call + ")";
    }
    if (fn.returnType.kind == TypeKind::Function) {
        return "::cp3::runtime::wrapNativeFunction<" + classify(fn.returnType).cpp + ">(" + call + ")";
    }
    if (isNativePointerType(fn.returnType)) {
        return classify(fn.returnType).cpp + "(" + call + ")";
    }
    if (fn.returnType.isNumber()) return "static_cast<double>(" + call + ")";
    if (fn.returnType.isNative()) {
        return "static_cast<" + classify(fn.returnType).cpp + ">(" + call + ")";
    }
    return call;
}

// The call itself: the recorded C++ name, the recorded arguments, and the
// result mapping.
std::string Generator::emitNativeCall(const CallExpr& c, const MemberExpr& m, bool cStringLength) {
    if (!m.object) return {};
    const auto scope = nativeScopeFor(*m.object);
    const NativeModule* module = scope.module;
    const NativeFunction* fn = nullptr;
    bool method = false;
    bool classMethod = false;
    bool constructor = false;
    bool selectedOverload = false;
    std::size_t overloadIndex = 0;
    if (const auto* signature = sema_.typeOf(m.nodeId);
        signature && signature->name.starts_with(kNativeOverloadTypePrefix)) {
        const auto start = signature->name.find(':') + 1;
        const auto parsed = std::from_chars(signature->name.data() + start,
            signature->name.data() + signature->name.size(), overloadIndex);
        selectedOverload = parsed.ec == std::errc{};
    }
    std::string staticOwner;
    if (module != nullptr) {
        fn = findNativeFunction(scope, m.property);
        if (fn == nullptr) {
            const auto* cls = findNativeClass(scope, m.property);
            if (cls && overloadIndex < cls->constructors.size()) {
                fn = &cls->constructors[overloadIndex];
                constructor = true;
            } else {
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
                    expected_ = field->arrayLength != 0 ? Type::array(field->type.parts.front()) : field->type;
                    std::string value = expr(*prop->value);
                    expected_ = saved;
                    const std::string target = "record->" + field->cppName;
                    if (field->arrayLength != 0) {
                        body += "::cp3::runtime::initNativeArray(" + target + ", " + value + "); ";
                    } else {
                        if (isNativeRecordType(field->type)) value = "*(" + value + ")";
                        if (isNativePointerType(field->type)) value = "(" + value + ").data()";
                        body += target + " = " + value + "; ";
                    }
                }
                return "[&]() { " + body + "return record; }()";
            }
        }
    } else {
        if (m.object->kind == NodeKind::MemberExpr) {
            const auto& owner = static_cast<const MemberExpr&>(*m.object);
            if (owner.object) {
                if (const auto scope = nativeScopeFor(*owner.object)) {
                    if (const auto* cls = findNativeClass(scope, owner.property)) {
                        if (const auto* candidate = cls->findMethod(m.property, true)) {
                            staticOwner = cls->cppQualified;
                            fn = candidate;
                        }
                    }
                }
            }
        }
        const Type receiver = effectiveType(*m.object);
        if (m.property == "cast" && isNativePointerType(effectiveType(c)) && c.arguments.empty()) {
            const auto& result = effectiveType(c);
            const auto type = classify(result.parts.front()).cpp;
            if (isNativePointerType(receiver)) return "(" + expr(*m.object) + ").cast<" + type + ", " + type + ">()";
            if (isNativeHandleType(receiver)) {
                return "::cp3::runtime::castOpaqueNativePointer<" + type + ", " + type + ">(" + expr(*m.object) + ")";
            }
        }
        if (isNativePointerType(receiver)) {
            if ((m.property == "asArray" || m.property == "offset") && c.arguments.size() == 1 && c.arguments.front()) {
                return "(" + expr(*m.object) + ")." + m.property + "(" + indexOperandText(*c.arguments.front()) + ")";
            }
            if (m.property == "isNull" && c.arguments.empty()) return "(" + expr(*m.object) + ").isNull()";
        }
        if (isNativeCallbackRegistrationType(receiver) && c.arguments.empty() && m.property == "release") {
            return "[&]() { const auto cp3_registration = " + expr(*m.object) +
                   "; cp3_registration->release(); }()";
        }
        if (isNativeCallbackSubscriptionType(receiver) && c.arguments.empty() &&
            (m.property == "dispatch" || m.property == "close")) {
            // The listener can release aliases to its subscription while it runs.
            return "[&]() { const auto cp3_subscription = " + expr(*m.object) +
                   "; return cp3_subscription->" + m.property + "(); }()";
        }
        for (const NativeBinding& binding : options_.nativeBindings) {
            if (fn != nullptr) break;
            fn = findNativeClassMethod(binding.module, receiver, m.property);
            if (fn != nullptr) {
                classMethod = true;
                break;
            }
            fn = findNativeMethod(binding.module, receiver, m.property);
            if (fn != nullptr) {
                method = true;
                break;
            }
        }
        if (fn == nullptr) {
            if (isNativeHandleType(receiver) && m.property == "isNull" && c.arguments.empty()) {
                return "(" + expr(*m.object) + " == nullptr)";
            }
            return {};
        }
    }

    if (!constructor && overloadIndex != 0) {
        if (overloadIndex > fn->overloads.size()) return {};
        fn = &fn->overloads[overloadIndex - 1];
    }
    if (cStringLength && !fn->returnsCStr) return {};

    if (!fn->bufferRetentionGroup.empty()) {
        if (module == nullptr || c.arguments.size() != 1 || !c.arguments.front()) return {};
        const auto& param = fn->params.front();
        const auto saved = expected_;
        expected_ = param.type;
        const auto expression = expr(*c.arguments.front());
        expected_ = saved;
        const auto group = cppStringLiteral(module->id + ":" + fn->bufferRetentionGroup);
        const auto pointer = "reinterpret_cast<" + param.cppPointer + ">(cp3_buffer.nativeWritableData())";
        const auto length = fn->releasesBuffer ? std::string() :
            ", cp3_buffer.nativeSize<" + param.cppLength + ">()";
        needsBuffer_ = true;
        return "[&]() { auto cp3_buffer = " + expression +
               "; ::cp3::runtime::buffer::withNativeBufferPin(" + group + ", cp3_buffer, " +
               (fn->releasesBuffer ? "true" : "false") + ", [&]() { ::" + fn->cppName +
               "(" + pointer + length + "); }); }()";
    }

    if (!fn->queuedCallbackStopCpp.empty()) {
        if (c.arguments.size() != 1 || !c.arguments.front()) return {};
        const auto saved = expected_;
        expected_ = fn->params.front().type;
        const auto thisUses = thisUses_;
        const std::string callback = expr(*c.arguments.front());
        expected_ = saved;
        if (thisUses_ != thisUses) {
            reportUnsupported(c, diagcode::kTypeMismatch,
                              "a queued native callback cannot capture a borrowed 'this'");
            return "0.0";
        }
        return "::cp3::runtime::startQueuedNativeCallback(&::" + fn->cppName +
               ", &::" + fn->queuedCallbackStopCpp + ", " + callback + ")";
    }

    if (fn->releasesCallbacks) {
        const auto group = cppStringLiteral(module->id + ":" + fn->callbackRetentionGroup);
        return "[&]() { ::" + fn->cppName + "(); ::cp3::runtime::releaseNativeCallbacks(" + group + "); }()";
    }
    const bool retainedCallback = isNativeCallbackRegistrationType(effectiveType(c)) ||
        !fn->callbackRetentionGroup.empty();
    const bool generic = fn->functionTemplate || fn->macroOperator;
    const bool expandedTemplate = fn->functionTemplate && !fn->templateParameters.empty();
    const std::vector<Type>* templateArgs = nullptr;
    if (expandedTemplate) {
        const auto found = sema_.nativeTemplateArguments.find(c.nodeId);
        if (found == sema_.nativeTemplateArguments.end() || found->second.size() != fn->templateParameters.size()) return {};
        templateArgs = &found->second;
    }
    const Type concrete = generic ? effectiveType(c) : Type::unknown();
    const std::string concreteCpp = generic ? classify(concrete).cpp : std::string();
    std::string prologue;
    if (classMethod) {
        std::string receiver = expr(*m.object);
        if (isNativeHandleType(effectiveType(*m.object))) receiver = "::cp3::runtime::requireNativeRecord(" + receiver + ")";
        prologue = "auto cp3_native_receiver = " + receiver + "; ";
    }
    if (retainedCallback) {
        // Registration bridges can receive notifications on foreign threads
        // even when the importing file contains no explicit async code.
        needsEventLoop_ = true;
        const auto result = classify(fn->returnType).cpp;
        prologue += "auto cp3_registration = std::make_shared<::cp3::runtime::NativeCallbackRegistration<" +
                    result + ">>(); ";
    }
    std::string callbackChecks;
    std::vector<std::string> args;
    std::vector<std::string> scalarPointerOwners;
    for (std::size_t i = 0; i < fn->params.size(); ++i) {
        const NativeParam& param = fn->params[i];
        const Expr* arg = (method && i == 0) ? m.object.get()
            : i - static_cast<std::size_t>(method) < c.arguments.size()
                ? c.arguments[i - static_cast<std::size_t>(method)].get() : nullptr;
        if (arg == nullptr) {
            if (param.hasDefault) break;
            return {};
        }
        const auto saved = expected_;
        if (param.kind == NativeParamKind::PointerArguments) {
            if (arg->kind != NodeKind::ArrayLiteral) {
                if (effectiveType(*arg).kind != TypeKind::Null) return {};
                args.push_back("nullptr");
                continue;
            }
            const auto& list = static_cast<const ArrayLiteral&>(*arg);
            std::vector<std::string> slots;
            const auto listName = nativeTempName(i);
            for (const auto& element : list.elements) {
                if (!element) return {};
                const Type type = effectiveType(*element);
                if (!isNativePointerArgument(type)) return {};
                const auto slot = listName + "_slot" + std::to_string(slots.size());
                expected_ = type.literalBaseType();
                const std::string value = expr(*element);
                expected_ = saved;
                if (isNativePointerType(type)) prologue += "auto " + slot + " = (" + value + ").data(); ";
                else prologue += classify(type.literalBaseType()).cpp + " " + slot + " = " + value + "; ";
                slots.push_back("&" + slot);
            }
            if (!slots.empty()) {
                prologue += "void* " + listName + "[] = {" + joinStrings(slots, ", ") + "}; ";
            }
            args.push_back(slots.empty() ? "nullptr" : listName);
            continue;
        }
        if (param.kind == NativeParamKind::BufferRecord) {
            if (arg->kind != NodeKind::ObjectLiteral) return {};
            const auto& literal = static_cast<const ObjectLiteral&>(*arg);
            const std::string record = nativeTempName(i) + "_record";
            const std::string buffer = nativeTempName(i) + "_buffer";
            prologue += "::" + param.recordType + " " + record + "{}; ";
            for (const auto& prop : literal.properties) {
                if (!prop || !prop->value) continue;
                const auto name = nativePropertyName(*prop);
                const auto field = std::find_if(param.recordFields.begin(), param.recordFields.end(),
                    [&](const NativeField& field) { return field.name == name; });
                if (field == param.recordFields.end()) continue;
                expected_ = field->type;
                const std::string expression = expr(*prop->value);
                if (name == "data") {
                    prologue += "auto " + buffer + " = " + expression + "; " +
                                record + ".data = reinterpret_cast<" + field->cppType +
                                ">(" + buffer + ".nativeWritableData()); " + record +
                                ".size = " + buffer + ".nativeSize<" + param.cppLength + ">(); ";
                } else {
                    prologue += record + "." + field->cppName + " = " + expression + "; ";
                }
            }
            expected_ = saved;
            needsBuffer_ = true;
            args.push_back("&" + record);
            continue;
        }
        // C can directly borrow a static UTF-8 literal. Materializing a CP3
        // string solely to call c_str() would allocate for longer literals.
        if (!generic && param.kind == NativeParamKind::CStr && takesCharPointer(param.cppType) &&
            arg->kind == NodeKind::StringLiteral) {
            args.push_back(cppStringLiteral(static_cast<const StringLiteral&>(*arg).value));
            continue;
        }
        if (!generic && param.kind == NativeParamKind::HandleArray &&
            isNativePointerType(param.type.parts.front())) {
            const auto table = nativeTempName(i) + "_views";
            const auto actual = effectiveType(*arg);
            expected_ = acceptsNativeArrayView(param, actual) ? actual : param.type;
            const auto value = expr(*arg);
            expected_ = saved;
            prologue += "::cp3::runtime::NativePointerTable " + table + "(" + value + ", " +
                        std::to_string(param.arrayLength) + "); ";
            args.push_back(table + ".data()");
            continue;
        }
        // A short, fresh argument list has a known size. Build the actual C
        // pointer table in stack storage without constructing a CP3 vector or
        // a second vector of C pointers. Evaluate nonliteral elements once,
        // in source order, and keep their values alive through the call.
        if (!generic && (param.kind == NativeParamKind::StringArray || param.kind == NativeParamKind::HandleArray) &&
            arg->kind == NodeKind::ArrayLiteral) {
            const auto& literal = static_cast<const ArrayLiteral&>(*arg);
            constexpr std::size_t stackPointerSlots = 32;
            if (literal.elements.size() <= stackPointerSlots &&
                std::all_of(literal.elements.begin(), literal.elements.end(), [](const auto& element) {
                    return element && element->kind != NodeKind::SpreadElement;
                })) {
                const bool strings = param.kind == NativeParamKind::StringArray;
                const auto elementCpp = classify(param.type.parts.front()).cpp;
                const auto table = nativeTempName(i) + "_pointers";
                std::vector<std::string> values;
                for (const auto& element : literal.elements) {
                    if (strings && element->kind == NodeKind::StringLiteral) {
                        values.push_back(cppStringLiteral(static_cast<const StringLiteral&>(*element).value));
                        continue;
                    }
                    const auto slot = table + "_value" + std::to_string(values.size());
                    expected_ = param.type.parts.front();
                    const auto value = expr(*element);
                    expected_ = saved;
                    prologue += elementCpp + " " + slot + " = " + value + "; ";
                    values.push_back(strings ? slot + ".c_str()" : slot);
                }
                if (!values.empty()) {
                    prologue += (strings ? "const char*" : elementCpp) + " " + table + "[] = {" +
                        joinStrings(values, ", ") + "}; ";
                }
                if (values.size() < param.arrayLength) {
                    prologue += "::cp3::runtime::nativeRequireArraySize(" + std::to_string(values.size()) +
                                ", " + std::to_string(param.arrayLength) + "); ";
                }
                args.push_back(values.empty() ? "nullptr" : table);
                continue;
            }
        }
        const Type actual = effectiveType(*arg);
        const bool convertsObject = std::find(param.implicitFrom.begin(), param.implicitFrom.end(),
                                              actual) != param.implicitFrom.end();
        const auto typedArray = nativeTypedArrayName(param);
        const bool typedView = !typedArray.empty() && actual.kind == TypeKind::Class && actual.name == typedArray;
        const bool borrowedView = acceptsNativeArrayView(param, actual);
        const bool scalarPointer = isNativePointerType(param.type) && !isNativePointerType(actual) && !actual.isNull() &&
            (param.type.parts.front().isNative() || param.type.parts.front().isNumber() || param.type.parts.front().isBoolean() ||
             isNativeEnumType(param.type.parts.front()));
        Type genericParam = concrete;
        if (expandedTemplate) {
            genericParam = param.type;
            if (param.type.kind == TypeKind::TypeParam) {
                const auto parameter = std::find_if(fn->templateParameters.begin(), fn->templateParameters.end(),
                    [&](const NativeTemplateParameter& item) { return item.name == param.type.name; });
                if (parameter == fn->templateParameters.end()) return {};
                genericParam = (*templateArgs)[static_cast<std::size_t>(parameter - fn->templateParameters.begin())];
            }
        }
        expected_ = generic ? genericParam : scalarPointer ? param.type.parts.front() :
            (typedView || convertsObject || isNativePointerType(actual)) ? actual : param.type;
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
            prologue += classify(genericParam).cpp + " " + temp + " = " + value + "; ";
            args.push_back(temp);
            continue;
        }
        switch (param.kind) {
            case NativeParamKind::Callback: {
                if (actual.isNull()) {
                    value = "static_cast<" + param.cppPointer + ">(nullptr)";
                    break;
                }
                if (isNativeFunctionPointerType(actual)) {
                    value = "::cp3::runtime::unwrapNativeFunction<" + param.cppPointer + ">(" + value + ")";
                    break;
                }
                const auto temp = nativeTempName(i);
                std::vector<std::string> inputs;
                for (std::size_t j = 0; j + 1 < param.type.parts.size(); ++j) {
                    inputs.push_back(classify(param.type.parts[j]).cpp);
                }
                value = "::cp3::runtime::adaptNativeCallback<" + joinStrings(inputs, ", ") + ">(" + value + ")";
                if (retainedCallback) {
                    prologue += "auto " + temp + " = cp3_registration->add<" +
                                param.cppPointer + ">(" + value + "); ";
                    value = temp;
                } else {
                    prologue += "::cp3::runtime::NativeCallback<" + param.cppPointer +
                                "> " + temp + "(" + value + "); ";
                    callbackChecks += temp + ".rethrowIfFailed(); ";
                    value = temp + ".pointer()";
                }
                break;
            }
            case NativeParamKind::CStr:
                if (takesCharPointer(param.cppType)) value = "(" + value + ").c_str()";
                break;
            case NativeParamKind::WideCStr: {
                // Keep transcoded code units alive until the native call returns.
                const auto temp = nativeTempName(i) + "_wide";
                needsString_ = true;
                prologue += "auto " + temp + " = ::cp3::runtime::strings::nativeWideText(" + value + "); ";
                value = "reinterpret_cast<" + param.cppPointer + ">(" + temp + ".c_str())";
                break;
            }
            case NativeParamKind::FileHandle:
                if (actual.isNull()) value = "nullptr";
                else if (!isNativeHandleType(actual)) {
                    needsFs_ = true;
                    value = "(" + value + (param.consumesFile ? ").nativeReleaseFile()" : ").nativeFile()");
                }
                break;
            case NativeParamKind::RecordArray: {
                const auto table = nativeTempName(i) + "_records";
                prologue += "::cp3::runtime::NativeRecordArray<" + param.cppPointer + "> " + table +
                            "(" + value + ", " + std::to_string(param.arrayLength) + "); ";
                value = table + ".data()";
                break;
            }
            case NativeParamKind::HandleArray: {
                const auto slots = nativeTempName(i) + "_handles";
                const auto element = classify(param.type.parts.front()).cpp;
                if (arg->kind == NodeKind::ArrayLiteral && actual == param.type) {
                    prologue += "const auto " + slots + " = " + value + "; ";
                    if (param.arrayLength) prologue += "::cp3::runtime::nativeRequireArraySize(" + slots +
                        "->size(), " + std::to_string(param.arrayLength) + "); ";
                    value = slots + "->data()";
                    break;
                }
                const auto writable = param.arrayParameter
                    ? ", !std::is_const_v<std::remove_pointer_t<" + param.cppPointer + ">>" : "";
                prologue += "::cp3::runtime::NativeHandleTable<" + element + writable + "> " + slots +
                            "(" + value + ", " + std::to_string(param.arrayLength) + "); ";
                value = slots + ".data()";
                break;
            }
            case NativeParamKind::StringArray: {
                if (borrowedView) {
                    if (param.arrayLength) {
                        const auto view = nativeTempName(i) + "_strings";
                        prologue += "const auto " + view + " = " + value +
                            "; ::cp3::runtime::nativeRequireArraySize(" + view + ".size(), " +
                            std::to_string(param.arrayLength) + "); ";
                        value = view;
                    }
                    value = "(" + value + ").data()";
                    break;
                }
                const auto strings = nativeTempName(i) + "_strings";
                const auto pointers = nativeTempName(i) + "_pointers";
                if (arg->kind == NodeKind::ArrayLiteral) {
                    prologue += "const auto " + strings + " = " + value + "; ";
                    if (param.arrayLength) prologue += "::cp3::runtime::nativeRequireArraySize(" + strings +
                        "->size(), " + std::to_string(param.arrayLength) + "); ";
                    prologue += "std::vector<const char*> " + pointers + "; " +
                                pointers + ".reserve(" + strings + "->size()); " +
                                "for (const auto& cp3_string : *" + strings + ") " +
                                pointers + ".push_back(cp3_string.c_str()); ";
                } else {
                    prologue += "::cp3::runtime::NativeStringTable " + pointers +
                        "(*(" + value + "), " + std::to_string(param.arrayLength) + "); ";
                }
                value = pointers + ".data()";
                break;
            }
            case NativeParamKind::CppSequence:
                value = "::cp3::runtime::nativeSequence<" + param.cppType + ">(" + value + ")";
                break;
            case NativeParamKind::CppSharedPointer:
                break;
            case NativeParamKind::CppReference:
                if (isNativeHandleType(actual)) value = "::cp3::runtime::requireNativeRecord(" + value + ")";
                value = "*(" + value + ")";
                break;
            case NativeParamKind::ByteBuffer:
            case NativeParamKind::MutableByteBuffer: {
                const bool writable = param.kind == NativeParamKind::MutableByteBuffer;
                const std::string pointer = param.cppPointer.empty()
                    ? "const unsigned char*" : param.cppPointer;
                const std::string data = "reinterpret_cast<" + pointer + ">((" + value +
                    (borrowedView ? ").data())" : writable ? ").nativeWritableData())" : ").nativeReadData())");
                const std::string size = "(" + value + ").size()";
                if (param.arrayParameter) {
                    if (param.arrayLength != 0) prologue += "::cp3::runtime::nativeRequireArraySize(" + size + ", " +
                        std::to_string(param.arrayLength) + "); ";
                    value = data;
                } else {
                    args.push_back(data);
                    if (borrowedView) {
                        value = "::cp3::runtime::nativeLength<" +
                                (param.cppLength.empty() ? "std::size_t" : param.cppLength) +
                                ">(" + size + ")";
                    } else {
                        value = "(" + value + ")" + (param.cppLength.empty() ? ".size()"
                            : ".nativeSize<" + param.cppLength + ">()");
                    }
                }
                if (!borrowedView) needsBuffer_ = true;
                break;
            }
            case NativeParamKind::NumberArray:
            case NativeParamKind::MutableInt32Array: {
                if (borrowedView) {
                    const auto size = "(" + value + ").size()";
                    if (param.arrayParameter) {
                        if (param.arrayLength != 0) prologue += "::cp3::runtime::nativeRequireArraySize(" + size + ", " +
                            std::to_string(param.arrayLength) + "); ";
                        value = "(" + value + ").data()";
                    } else {
                        args.push_back("(" + value + ").data()");
                        value = "::cp3::runtime::nativeLength<" +
                                (param.cppLength.empty() ? "std::size_t" : param.cppLength) +
                                ">(" + size + ")";
                    }
                    break;
                }
                const auto temp = nativeTempName(i) + "_view";
                const auto pointer = param.cppPointer.empty() ? "int*" : param.cppPointer;
                if (typedView) {
                    const char* tag = familyTag(actual.name);
                    if (!tag) return {};
                    prologue += "::cp3::runtime::NativeTypedArray<" + pointer +
                                ", ::cp3::runtime::" + tag + "> " + temp + "(" + value + "); ";
                    needsTypedArray_ = true;
                } else {
                    const auto element = classify(param.type.parts.front()).cpp;
                    prologue += "::cp3::runtime::NativeNumberArray<" + pointer + ", " +
                                element + "> " + temp + "(" + value + "); ";
                }
                if (param.arrayParameter) {
                    if (param.arrayLength != 0) prologue += "::cp3::runtime::nativeRequireArraySize(" + temp +
                        ".size(), " + std::to_string(param.arrayLength) + "); ";
                    value = temp + ".data()";
                } else {
                    args.push_back(temp + ".data()");
                    value = "::cp3::runtime::nativeLength<" +
                            (param.cppLength.empty() ? "std::size_t" : param.cppLength) +
                            ">(" + temp + ".size())";
                }
                break;
            }
            case NativeParamKind::RecordPointer:
                if (isNativeRecordType(effectiveType(*arg))) value = "(" + value + ").get()";
                break;
            default:
                if (isNativeRecordType(param.type) || isNativeClassType(param.type)) {
                    value = "*(" + value + ")";
                } else if (isNativePointerType(param.type)) {
                    if (scalarPointer) {
                        const auto storage = "std::remove_cv_t<std::remove_pointer_t<" + param.cppType + ">>";
                        const auto slot = nativeTempName(i) + "_scalar";
                        if (isNativePointerType(fn->returnType)) {
                            prologue += "auto " + slot + " = std::make_shared<" + storage + ">(" + value + "); ";
                            scalarPointerOwners.push_back(slot);
                            value = slot + ".get()";
                        } else {
                            const auto binding = sema_.resolvedBindings.find(arg->nodeId);
                            const auto symbol = binding == sema_.resolvedBindings.end() ? sema_.symbols.end() :
                                sema_.symbols.find(binding->second);
                            if (arg->kind == NodeKind::Identifier && symbol != sema_.symbols.end() &&
                                symbol->second.isConst && actual.literalBaseType() == param.type.parts.front()) {
                                const auto source = slot + "_source";
                                prologue += "const auto& " + source + " = " + value + "; " +
                                    "::cp3::runtime::NativeConstScalarInput<" + param.cppType +
                                    ", std::remove_cvref_t<decltype(" + source + ")>> " + slot + "(" + source + "); ";
                                value = slot + ".data()";
                            } else {
                                prologue += storage + " " + slot + " = " + value + "; ";
                                value = "&" + slot;
                            }
                        }
                    } else if (actual.isNull()) {
                        value = "nullptr";
                    } else {
                        value = "(" + value + ").data()";
                    }
                } else if (isNativeHandleType(param.type) && (isNativeClassType(actual) || isNativeRecordType(actual))) {
                    value = "(" + value + ").get()";
                } else if (selectedOverload && !param.cppType.empty() &&
                           (param.type.isNative() || param.type.isNumber() || param.type.isBoolean())) {
                    value = "static_cast<" + param.cppType + ">(" + value + ")";
                }
                break;
        }
        args.push_back(std::move(value));
    }
    if (fn->scalarOutput || fn->handleOutputZeroSuccess || fn->handleOutputVoid ||
        !fn->pointerLengthType.empty() ||
        fn->copiesByteResult || !fn->unionOutput.empty()) {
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
            if (type.isString() && arg.kind == NodeKind::StringLiteral) {
                args.push_back(cppStringLiteral(static_cast<const StringLiteral&>(arg).value));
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
    std::vector<std::string> outputSlots;
    for (const auto& output : fn->outputs) {
        if (output.cppIndex > args.size()) return {};
        const auto slot = "cp3_native_out" + std::to_string(outputSlots.size());
        prologue += "std::type_identity_t<" + output.cppType + "> " + slot + "{}; ";
        args.insert(args.begin() + static_cast<std::ptrdiff_t>(output.cppIndex), "&" + slot);
        outputSlots.push_back(slot);
    }
    std::string qualified = fn->cppName;
    if (module && !module->isolatedRuntime.empty()) {
        const auto path = cppStringLiteral(isolatedNativeRuntimePath(*module).generic_string());
        qualified = "([] { static const auto cp3_symbol = ::cp3::runtime::loadNativeFunction<" +
            fn->cAbiType + ">(" + path + ", " + cppStringLiteral(fn->cppName) +
            "); return cp3_symbol; }())";
    } else if (classMethod) qualified = "cp3_native_receiver->" + qualified;
    else if (!staticOwner.empty()) qualified = "::" + staticOwner + "::" + qualified;
    else if (!fn->macroOperator && !qualified.starts_with("::")) qualified = "::" + qualified;
    if (expandedTemplate) {
        std::vector<std::string> instantiated;
        for (std::size_t i = 0; i < templateArgs->size(); ++i) {
            const auto& selected = (*templateArgs)[i];
            const auto& parameter = fn->templateParameters[i];
            if (parameter.valueType.isUnknown()) {
                instantiated.push_back(classify(selected).cpp);
                continue;
            }
            bool negative = false;
            unsigned __int128 magnitude = 0;
            if (!parseExactIntegerLiteral(selected.numberRaw, negative, magnitude)) return {};
            const auto token = [](unsigned __int128 value) {
                const auto high = static_cast<unsigned long long>(value >> 64);
                const auto low = static_cast<unsigned long long>(value);
                if (high == 0) return std::to_string(low) + "ULL";
                return "((static_cast<unsigned __int128>(" + std::to_string(high) + "ULL) << 64) | " +
                    std::to_string(low) + "ULL)";
            };
            const std::string value = negative && magnitude != 0
                ? "(-static_cast<__int128>(" + token(magnitude - 1) + ") - 1)" : token(magnitude);
            instantiated.push_back("static_cast<" + classify(parameter.valueType).cpp + ">(" + value + ")");
        }
        qualified += "<" + joinStrings(instantiated, ", ") + ">";
    } else if (fn->functionTemplate) qualified += "<" + concreteCpp + ">";
    const std::string call = qualified + "(" + joinStrings(args, ", ") + ")";
    std::string keepAlive;
    if (isNativePointerType(fn->returnType) && !scalarPointerOwners.empty()) {
        if (scalarPointerOwners.size() == 1) keepAlive = ".keepAlive(" + scalarPointerOwners.front() + ")";
        else {
            prologue += "auto cp3_scalar_owners = std::make_shared<std::vector<std::shared_ptr<const void>>>("
                        "std::initializer_list<std::shared_ptr<const void>>{" + joinStrings(scalarPointerOwners, ", ") + "}); ";
            keepAlive = ".keepAlive(cp3_scalar_owners)";
        }
    }
    if (retainedCallback) {
        std::string body = prologue;
        if (!fn->callbackRetentionGroup.empty()) {
            const auto group = cppStringLiteral(module->id + ":" + fn->callbackRetentionGroup);
            // Install the ownership record before entering native code so an
            // allocation failure cannot lose the release responsibility.
            body += "::cp3::runtime::retainNativeCallbacks(" + group + ", cp3_registration); ";
        }
        body += "cp3_registration->commit(); ";
        if (fn->returnType.isVoid()) body += call + "; ";
        else body += "cp3_registration->result = " + nativeResultText(*fn, call) + keepAlive + "; ";
        if (fn->callbackRetentionGroup.empty()) body += "return cp3_registration; ";
        return "[&]() { " + body + "}()";
    }
    if (generic) return "[&]() -> " + concreteCpp + " { " + prologue + "return " + call + "; }()";
    if (!fn->outputs.empty()) {
        std::string result;
        std::vector<ObjectField> fields;
        if (!objectShapeOf(effectiveType(c), result, fields)) return {};
        std::vector<std::string> values;
        for (const auto& field : fields) {
            if (fn->preserveOutputStatus && field.name == "status") {
                values.push_back("static_cast<" + field.cpp + ">(cp3_status)");
                continue;
            }
            const auto slot = std::find_if(fn->outputs.begin(), fn->outputs.end(),
                [&](const NativeOutput& output) { return output.name == field.name; });
            if (slot == fn->outputs.end()) return {};
            const auto index = static_cast<std::size_t>(slot - fn->outputs.begin());
            values.push_back("::cp3::runtime::nativeCallbackValue<" + field.cpp + ">(" + outputSlots[index] + ")");
        }
        std::string body = prologue;
        if (fn->preserveOutputStatus) body += "const auto cp3_status = ";
        else if (fn->scalarOutputZeroSuccess) body += "const int cp3_status = ";
        body += call + "; " + callbackChecks;
        if (fn->scalarOutputZeroSuccess) {
            body += "if (cp3_status != 0) throw ::cp3::TypeError("
                    "std::string(\"native scalar output call failed with status \") + "
                    "std::to_string(cp3_status)); ";
        }
        return "[&]() { " + body + "return ::cp3::runtime::makeRef<" + result + ">(" + result +
               "{" + joinStrings(values, ", ") + "}); }()";
    }
    if (!fn->pointerLengthType.empty()) {
        return "[&]() { " + prologue + fn->pointerLengthType + " cp3_native_out{}; auto cp3_pointer = " +
               call + "; " + callbackChecks + "return " + classify(fn->returnType).cpp +
               "(cp3_pointer, cp3_native_out)" + keepAlive + "; }()";
    }
    if (fn->copiesByteResult) {
        needsBuffer_ = true;
        return "[&]() { " + prologue + "std::size_t cp3_native_out{}; auto cp3_bytes = " +
               call + "; " + callbackChecks +
               "return ::cp3::runtime::buffer::Buffer::copyNative(cp3_bytes, cp3_native_out); }()";
    }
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
        const std::string storage = fn->scalarOutputType.empty() ? "int" : fn->scalarOutputType;
        std::string body = prologue + storage + " cp3_native_out{}; ";
        if (fn->scalarOutputZeroSuccess) body += "const int cp3_status = ";
        body += call + "; " + callbackChecks;
        if (fn->scalarOutputZeroSuccess) {
            body += "if (cp3_status != 0) throw ::cp3::TypeError("
                    "std::string(\"native scalar output call failed with status \") + "
                    "std::to_string(cp3_status)); ";
        }
        return "[&]() { " + body + "return " + nativeResultText(*fn, "cp3_native_out") + "; }()";
    }
    if (fn->handleOutputZeroSuccess) {
        return "[&]() { " + prologue + classify(fn->returnType).cpp +
               " cp3_native_out = nullptr; const int cp3_status = " + call + "; " +
               callbackChecks +
               "if (cp3_status != 0) throw ::cp3::TypeError("
               "std::string(\"native output handle call failed with status \") + "
               "std::to_string(cp3_status)); return cp3_native_out; }()";
    }
    if (fn->handleOutputVoid) {
        return "[&]() { " + prologue + classify(fn->returnType).cpp +
               " cp3_native_out = nullptr; " + call + "; " + callbackChecks +
               "return cp3_native_out; }()";
    }
    const auto result = cStringLength ? "::cp3::runtime::nativeStringLength(" + call + ")" : nativeResultText(*fn, call);
    if (!callbackChecks.empty()) {
        if (fn->returnType.isVoid()) return "[&]() { " + prologue + call + "; " + callbackChecks + "}()";
        return "[&]() { " + prologue + "auto cp3_result = " + result + keepAlive +
               "; " + callbackChecks + "return cp3_result; }()";
    }
    if (prologue.empty()) return result;
    return "[&]() { " + prologue + "return " + result + keepAlive + "; }()";
}

// A member read of a native binding: `dm.Color` is the enum's C++ name and
// `dm.Color.Red` its member.
NativeScopeRef Generator::nativeScopeFor(const Expr& receiver) const {
    std::vector<std::string> path;
    const auto* root = nativeAccessPath(receiver, path);
    if (!root) return {};
    // A shadowing local with the same spelling is never lowered as a native call.
    const auto declaration = sema_.resolvedBindings.find(root->nodeId);
    if (declaration == sema_.resolvedBindings.end()) return {};
    const auto it = nativeAliases_.find(declaration->second);
    if (it == nativeAliases_.end()) return {};
    NativeScopeRef scope{it->second};
    for (const auto& part : path) scope = scope.child(part);
    return scope;
}

const NativeGlobal* Generator::nativeGlobalFor(const MemberExpr& m) const {
    return m.object ? findNativeGlobal(nativeScopeFor(*m.object), m.property) : nullptr;
}

std::string Generator::emitNativeMember(const MemberExpr& m, bool asTarget) {
    if (!m.object) return std::string();
    if (const auto* global = nativeGlobalFor(m)) {
        if (global->macroConstant) {
            const auto cpp = classify(global->type).cpp;
            return "static_cast<" + cpp + ">(" + global->cppName + ")";
        }
        return "::" + global->cppName;
    }
    const Type receiver = effectiveType(*m.object);
    // The byte count is the only observable result. Read it while the call's
    // temporaries still own the text, including when C returns an input alias.
    if (!asTarget && !m.optional && receiver.isString() && m.property == "length" &&
        m.object->kind == NodeKind::CallExpr) {
        const auto& call = static_cast<const CallExpr&>(*m.object);
        if (!call.optional && call.callee && call.callee->kind == NodeKind::MemberExpr) {
            const auto& callee = static_cast<const MemberExpr&>(*call.callee);
            if (!callee.optional && callee.object && nativeScopeFor(*callee.object)) {
                return emitNativeCall(call, callee, true);
            }
        }
    }
    if (isNativePointerType(receiver) && nativePointerBounded(receiver) && m.property == "length") {
        return "(" + expr(*m.object) + ").size()";
    }
    if (isNativeCallbackRegistrationType(receiver) && m.property == "result") {
        return "(" + expr(*m.object) + ")->result";
    }
    const bool record = isNativeRecordType(receiver);
    if (record || isNativeHandleType(receiver)) {
        for (const NativeBinding& binding : options_.nativeBindings) {
            const auto* field = findNativeField(binding.module, receiver, m.property);
            if (!field) continue;
            const auto object = expr(*m.object);
            const auto source = record ? "(" + object + ")" : "::cp3::runtime::requireNativeRecord(" + object + ")";
            if (asTarget) return source + "->" + field->cppName;
            if (field->type.kind == TypeKind::Function) {
                return "::cp3::runtime::wrapNativeFunction<" + classify(field->type).cpp + ">(" +
                       source + "->" + field->cppName + ")";
            }
            if (isNativePointerType(field->type) || isNativeRecordType(field->type)) {
                const auto prefix = "[&]() { auto cp3_parent = " + source + "; return ";
                const auto member = "cp3_parent->" + field->cppName;
                const auto cpp = classify(field->type).cpp;
                if (isNativeRecordType(field->type)) {
                    const auto owner = record ? "cp3_parent" : "std::shared_ptr<const void>{}";
                    return prefix + cpp + "(" + owner + ", std::addressof(" + member + ")); }()";
                }
                const auto length = field->arrayLength == 0 ? std::string() : ", " + std::to_string(field->arrayLength);
                const auto owner = record ? ".keepAlive(cp3_parent)" : "";
                return prefix + cpp + "(" + member + length + ")" + owner + "; }()";
            }
            // Packed scalar fields and bit-fields cannot bind to forwarding references.
            return "static_cast<" + classify(field->type).cpp + ">(" + source + "->" + field->cppName + ")";
        }
        if (record) return {};
    }
    if (isNativeEnumType(receiver)) {
        return nativeEnumMemberText(options_.nativeBindings, receiver, m.property);
    }
    if (isNativeHandleType(receiver)) {
        reportUnsupported(m, diagcode::kTypeMismatch,
                          "native handle methods must be called on their receiver");
        return "0.0";
    }
    if (isNativeClassType(receiver)) {
        reportUnsupported(m, diagcode::kTypeMismatch,
                          "native object methods must be called on their receiver");
        return "0.0";
    }
    const auto scope = nativeScopeFor(*m.object);
    if (!scope) return {};
    const NativeEnum* en = findNativeEnum(scope, m.property);
    if (!en && !asTarget) {
        if (const auto* owner = findNativeEnumerator(scope, m.property)) {
            return nativeEnumMemberOf(*scope.module,
                nativeEnumType(scope.module->id, owner->cppQualified), m.property);
        }
    }
    if (en == nullptr) return std::string();
    return en->cppQualified;
}

}  // namespace cp3
