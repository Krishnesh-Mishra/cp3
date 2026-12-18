// =============================================================================
// src/std/concurrency/codegen.cpp - `SharedResource<T>` lowering.
//
// OWNERSHIP: the std/concurrency family (src/std/concurrency/**). The
// dispatch arms live in emit/call/call_args.cpp (member calls) and
// emit/std/common.cpp (member reads); the needs flag drives the include in
// module_writer.cpp / emit/decl/program.cpp.
//
// LOWERING CONTRACT (runtime: cp3/parallel/shared_resource.hpp)
//   SharedResource.create(factory, methods?)
//     -> ::cp3::runtime::getOrCreate<T>(packageId, typeId, uniqueKey, factory)
//        with a fresh key per call (the address of a deliberately leaked
//        anchor allocation in the emitted IIFE - unique per invocation
//        across call sites), so every create() is an independent entry.
//   SharedResource.getOrCreate(key, factory, methods?)
//     -> ::cp3::runtime::getOrCreate<T>(packageId, typeId, key, factory)
//   packageId is compiler-derived from the calling unit's owning package
//   manifest (name@version from the nearest package.json above the unit's
//   source file; a standalone file falls back to "<unit>@0.0.0" - see
//   sharedPackageIdFor). typeId is a stable spelling of T (typeIdOf).
//   The factory is emitted verbatim (sync or async arrow, or a named
//   function value): the runtime runs it once on the owner thread and
//   drives an async factory's promise on the owner loop.
//   With adapters, the runtime promise is chained (`.then`) into
//   `Promise<std::pair<SharedResourceHandle<T>, Adapters>>` - the pair is
//   the C++ spelling of a handle carrying methods (classifySharedResource);
//   the adapters object is the ordinary cp3 object-literal lowering.
//
//   handle.release()       -> (handle).release()              (undefined)
//   handle.adapter(args)   -> (handle.second)->adapter(handle.first, args)
//   handle.method(args)    -> a pending Promise<R> settled on the caller's
//                             loop: the receiver's T copy and the args are
//                             evaluated on the caller thread, an OpGuard
//                             pins the entry, and a task carrying them is
//                             posted to the owner thread (postToOwner);
//                             the call runs there and the outcome is
//                             posted back (postFromThread + fulfill/
//                             rejectWith on the caller loop). An async
//                             T method returns Promise<U> on the owner
//                             thread; its settlement is chained the same
//                             way (flattened to the caller's Promise<U>).
//
// FORWARDING v1 BOUNDARY (enforced here, not faked): a forwarded method
// must lower to a plain C++ call on the T copy -
//   * a user-class method (`(value)->method(args)`, modelCallArgs-style
//     plain args; rest parameters and ref parameters are NO-GO), or
//   * a native-binding class method (real C++ method, Value parameters
//     only), or a native-binding handle method (the binding's free
//     function with the value as receiver argument, Value parameters
//     only; `isNull` forwards as a null check).
// Std nominal T methods ($network:*, Map, Date, Buffer, ...) have
// family-specific lowerings keyed on the receiver AST node and do not
// forward in v1: the call is a codegen diagnostic (use a methods adapter
// that closes over the operation, or call the method on a same-thread
// value). Bare handle member reads (a T field, a bound method value) are
// likewise NO-GO in v1 (emitSharedResourceHandleMember).
// =============================================================================
#include "detail/generator/generator.h"
#include "cp3/core/shared_memory_types.hpp"

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/class/class_model.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"

namespace cp3 {

using namespace detail;

namespace {
constexpr const char* kRuntimeNs = "::cp3::runtime::";
constexpr const char* kSharedResourceName = "SharedResource";

bool isSharedHandleType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == kSharedResourceName &&
           !t.parts.empty();
}

bool isAmbientType(const Type& t) {
    return t.kind == TypeKind::Object && t.name == "$ambient";
}

/// The adapters shape of a handle type (parts[1]), if it carries one.
std::optional<Type> sharedAdaptersOf(const Type& t) {
    if (isSharedHandleType(t) && t.parts.size() >= 2) return t.parts[1];
    return std::nullopt;
}

/// The C++ spelling of a `$network:` transport marker type, or "" when the
/// marker has no spelling here. (The sema shareable table in sema.cpp lists
/// the same markers; keep the two in step - the runtime classes live in
/// cp3/std/network/{tcp,udp,tls}.hpp under `cp3::runtime::network`.)
std::string networkCppOf(const Type& t) {
    if (t.kind != TypeKind::Object) return std::string();
    struct Row {
        const char* marker;
        const char* cpp;
    };
    static constexpr Row kRows[] = {
        {"$network:TcpSocket", "::cp3::runtime::network::TcpSocket"},
        {"$network:TcpServer", "::cp3::runtime::network::TcpServer"},
        {"$network:UdpSocket", "::cp3::runtime::network::UdpSocket"},
        {"$network:TlsSocket", "::cp3::runtime::network::TlsSocket"},
        {"$network:TlsServer", "::cp3::runtime::network::TlsServer"},
    };
    for (const Row& row : kRows) {
        if (t.name == row.marker) return row.cpp;
    }
    return std::string();
}

/// The C++ spelling of a shareable value type T ("" when unspellable).
std::string valueCppOf(const Type& raw) {
    Type t = raw;
    if (t.isLiteral()) t = t.literalBaseType();
    if (std::string net = networkCppOf(t); !net.empty()) return net;
    const CppInfo ci = classify(t);
    return ci.representable ? ci.cpp : std::string();
}

/// A stable identity spelling of T for the registry triple (the runtime
/// keeps only its SHA-256 digest). User/native/std names spell identically
/// in every unit that names the type, so cross-worker callers agree.
std::string typeIdOf(const Type& raw) {
    Type t = raw;
    if (t.isLiteral()) t = t.literalBaseType();
    switch (t.kind) {
        case TypeKind::Class: {
            if (t.parts.empty()) return t.name;
            std::string out = t.name + "<";
            for (std::size_t i = 0; i < t.parts.size(); ++i) {
                if (i != 0) out += ",";
                out += typeIdOf(t.parts[i]);
            }
            return out + ">";
        }
        case TypeKind::Object:
            return t.name;
        case TypeKind::Array:
            return t.parts.empty() ? std::string("array")
                                   : typeIdOf(t.parts.front()) + "[]";
        case TypeKind::Enum:
            return "enum:" + t.name;
        case TypeKind::Native:
            return "native:" + t.name;
        case TypeKind::Union:
        case TypeKind::Nullable: {
            std::string out;
            for (std::size_t i = 0; i < t.parts.size(); ++i) {
                if (i != 0) out += "|";
                out += typeIdOf(t.parts[i]);
            }
            return out;
        }
        default:
            return describe(t);
    }
}

/// One string field of a JSON object text (the naive manifest scan: the
/// manifests codegen reads carry plain `"name"`/`"version"` strings).
/// "" when absent or not a plain string.
std::string jsonStringField(const std::string& text, const std::string& field) {
    const std::string needle = "\"" + field + "\"";
    const std::size_t at = text.find(needle);
    if (at == std::string::npos) return std::string();
    std::size_t pos = text.find(':', at + needle.size());
    if (pos == std::string::npos) return std::string();
    ++pos;
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' ||
                                 text[pos] == '\r' || text[pos] == '\n')) {
        ++pos;
    }
    if (pos >= text.size() || text[pos] != '"') return std::string();
    ++pos;
    std::string out;
    while (pos < text.size()) {
        const char c = text[pos++];
        if (c == '"') return out;
        if (c == '\\' && pos < text.size()) {
            const char esc = text[pos++];
            switch (esc) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                default: out += esc; break;
            }
            continue;
        }
        out += c;
    }
    return std::string();
}

/// The compiler-derived package identity of the calling unit:
/// `<name>@<version>` from the owning package manifest (the nearest
/// package.json above the unit's source file; the same name/version
/// defaults the CLI's packageName/packageVersion apply). A standalone
/// file with no manifest above it falls back to the unit's module name at
/// version 0.0.0 - still a stable per-directory identity, shared by every
/// worker of the same program.
std::string sharedPackageIdFor(const SourceFile* file,
                               const std::string& moduleName) {
    namespace fs = std::filesystem;
    if (file != nullptr && (!file->canonicalPath.empty() || !file->path.empty())) {
        std::error_code ec;
        fs::path dir = fs::path(file->canonicalPath.empty() ? file->path
                                                           : file->canonicalPath)
                           .parent_path();
        // A relative source path (single-file invocation) anchors at the
        // compiler's working directory, where the manifest walk starts.
        dir = fs::absolute(dir.empty() ? fs::path(".") : dir, ec);
        for (int hops = 0; hops < 64 && !dir.empty(); ++hops) {
            const fs::path manifest = dir / "package.json";
            if (fs::is_regular_file(manifest, ec)) {
                std::ifstream in(manifest);
                std::string text((std::istreambuf_iterator<char>(in)),
                                 std::istreambuf_iterator<char>());
                std::string name = jsonStringField(text, "name");
                if (name.empty()) name = dir.filename().string();
                if (name.empty()) name = "package";
                std::string version = jsonStringField(text, "version");
                if (version.empty()) version = "0.0.0";
                return name + "@" + version;
            }
            const fs::path parent = dir.parent_path();
            if (parent.empty() || parent == dir) break;
            dir = parent;
        }
    }
    return (moduleName.empty() ? std::string("package") : moduleName) + "@0.0.0";
}

}  // namespace

namespace detail {

// The `SharedResource<T>` classify arm (declared in type_map.h): the
// runtime handle spelling, paired with the adapters object when the handle
// carries per-handle methods.
bool classifySharedResource(const Type& t, CppInfo& info) {
    if (!isSharedHandleType(t)) return false;
    const std::string valueCpp = valueCppOf(t.parts.front());
    if (valueCpp.empty()) return false;
    const std::string handle =
        std::string(kRuntimeNs) + "SharedResourceHandle<" + valueCpp + ">";
    info.type = t;
    info.shape = Shape::ClassRef;
    info.representable = true;
    if (const std::optional<Type> adapters = sharedAdaptersOf(t)) {
        // The adapters ride in a std::tuple of their std::function fields
        // (label order), NOT in the $o value struct: that struct emits at
        // global scope, before the module namespace its handle-typed
        // parameters name exists. The tuple spelling is only ever used
        // inside the module's own declarations/definitions.
        std::string structName;
        std::vector<ObjectField> fields;
        if (!objectShapeOf(*adapters, structName, fields)) return false;
        std::string tuple = "std::tuple<";
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (i != 0) tuple += ", ";
            tuple += fields[i].cpp;
        }
        tuple += ">";
        info.cpp = "std::pair<" + handle + ", " + tuple + ">";
        return true;
    }
    info.cpp = handle;
    return true;
}

}  // namespace detail

bool Generator::isSharedResourceCtorCall(const CallExpr& c,
                                         const MemberExpr& m) const {
    (void)c;
    if (!m.object || m.object->kind != NodeKind::Identifier) return false;
    if (m.property != "create" && m.property != "getOrCreate") return false;
    const std::string& name =
        static_cast<const Identifier&>(*m.object).name;
    return sharedResourceCtorNames_.count(name) != 0;
}

std::string Generator::emitSharedResourceCall(const CallExpr& c,
                                              const MemberExpr& m) {
    const bool isCreate = m.property == "create";
    const Type callType = effectiveType(c);
    if (!isPromiseType(callType) || callType.parts.size() != 1 ||
        !isSharedHandleType(callType.parts.front())) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: SharedResource." + m.property +
                               " cannot determine its resource type T "
                               "(sema did not record it)");
        return "0.0";
    }
    const Type handle = callType.parts.front();
    const Type value = handle.parts.front();
    const std::string valueCpp = valueCppOf(value);
    if (valueCpp.empty()) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: SharedResource." + m.property +
                               "'s resource type '" +
                               describe(value) +
                               "' has no C++ spelling for the registry");
        return "0.0";
    }
    needsSharedResource_ = true;
    needsEventLoop_ = true;

    const std::size_t factoryIndex = isCreate ? 0 : 1;
    if (c.arguments.size() <= factoryIndex || !c.arguments[factoryIndex]) {
        reportCodegenError(c, diagcode::kArityMismatch,
                           "arity mismatch: SharedResource." + m.property +
                               " is missing its factory argument");
        return "0.0";
    }
    const Expr& factoryArg = *c.arguments[factoryIndex];
    std::string factoryText;
    if (factoryArg.kind == NodeKind::ArrowFunction) {
        factoryText = emitArrow(static_cast<const ArrowFunction&>(factoryArg),
                                {});
    } else {
        factoryText = expr(factoryArg);
    }
    const std::size_t cleanupIndex = factoryIndex + 2;
    if (c.arguments.size() > cleanupIndex && c.arguments[cleanupIndex]) {
        const Expr& cleanup = *c.arguments[cleanupIndex];
        factoryText += ", ";
        factoryText += cleanup.kind == NodeKind::ArrowFunction
            ? emitArrow(static_cast<const ArrowFunction&>(cleanup), {valueCpp})
            : expr(cleanup);
    }

    const std::string packageId =
        sharedPackageIdFor(unitSourceFile_, moduleName_);
    // The native spelling includes the declaring module and concrete
    // specialization. Two same-named classes in a package remain distinct.
    const std::string typeId = typeIdOf(value) + "|" + valueCpp;
    std::string runtimeCall;
    if (isCreate) {
        // A fresh key per invocation: the entry identity is unique, so
        // every create() is its own resource (the factory always runs).
        // The uniqueness anchor is a deliberately leaked allocation: its
        // address is unique for the process lifetime across every call
        // site (a per-site static counter would collide across sites).
        runtimeCall =
            "[&]() { auto cp3_sr_anchor = new std::uint8_t(0); "
            "std::string cp3_sr_key = std::string(\"\\x1f\" \"cp3-create\" \"\\x1f\") + "
            "std::to_string(reinterpret_cast<std::uintptr_t>(cp3_sr_anchor)); return " +
            std::string(kRuntimeNs) + "getOrCreate<" + valueCpp + ">(" +
            cppStringLiteral(packageId) + ", " + cppStringLiteral(typeId) +
            ", std::string_view(cp3_sr_key), " + factoryText + "); }()";
    } else {
        if (c.arguments.empty() || !c.arguments.front()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "arity mismatch: SharedResource.getOrCreate "
                               "is missing its key argument");
            return "0.0";
        }
        runtimeCall = std::string(kRuntimeNs) + "getOrCreate<" + valueCpp +
                      ">(" + cppStringLiteral(packageId) + ", " +
                      cppStringLiteral(typeId) + ", " +
                      expr(*c.arguments.front()) + ", " + factoryText + ")";
    }

    const std::optional<Type> adapters = sharedAdaptersOf(handle);
    const std::size_t methodsIndex = isCreate ? 1 : 2;
    if (!adapters || c.arguments.size() <= methodsIndex ||
        !c.arguments[methodsIndex] ||
        c.arguments[methodsIndex]->kind == NodeKind::UndefinedLiteral ||
        c.arguments[methodsIndex]->kind == NodeKind::NullLiteral) {
        return runtimeCall;
    }
    // Build the adapters tuple (see classifySharedResource for why a
    // std::tuple, not the $o value struct): one std::function per adapter
    // field, in shape-label order. Literal entries are emitted here with
    // explicit parameter spellings (the plain handle first); a binding-held
    // adapters object contributes its field reads.
    const Expr& adaptersArg = *c.arguments[methodsIndex];
    std::string structName;
    std::vector<ObjectField> fields;
    if (!objectShapeOf(*adapters, structName, fields)) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: SharedResource." + m.property +
                               "'s methods adapters shape cannot be spelled "
                               "for the handle");
        return "0.0";
    }
    const std::string handlePlainCpp = std::string(kRuntimeNs) +
                                       "SharedResourceHandle<" + valueCpp + ">";
    std::vector<std::string> tupleParts;
    auto fieldOf = [&fields](const std::string& name) -> const ObjectField* {
        for (const ObjectField& f : fields) {
            if (f.name == name) return &f;
        }
        return nullptr;
    };
    if (adaptersArg.kind == NodeKind::ObjectLiteral) {
        const auto& literal = static_cast<const ObjectLiteral&>(adaptersArg);
        std::vector<std::string> seen;
        for (const auto& propPtr : literal.properties) {
            if (!propPtr || !propPtr->value) continue;
            const ObjectProperty& prop = *propPtr;
            if (prop.value->kind == NodeKind::SpreadElement) continue;
            std::string name;
            if (!prop.computed && prop.key) {
                if (prop.key->kind == NodeKind::Identifier) {
                    name = static_cast<const Identifier&>(*prop.key).name;
                } else if (prop.key->kind == NodeKind::StringLiteral) {
                    name = static_cast<const StringLiteral&>(*prop.key).value;
                }
            }
            if (name.empty()) continue;
            bool dup = false;
            for (const std::string& s : seen) dup = dup || s == name;
            if (dup) continue;
            seen.push_back(name);
            const ObjectField* field = fieldOf(name);
            if (field == nullptr) continue;
            Expr& entry = *prop.value;
            if (entry.kind == NodeKind::ArrowFunction) {
                const auto& arrow = static_cast<const ArrowFunction&>(entry);
                std::vector<std::string> context;
                const Type& ft = field->type;
                const std::size_t params =
                    ft.kind == TypeKind::Function && !ft.parts.empty()
                        ? ft.parts.size() - 1
                        : arrow.params.size();
                for (std::size_t i = 0; i < params; ++i) {
                    if (i == 0) {
                        context.push_back(handlePlainCpp);
                    } else if (ft.kind == TypeKind::Function &&
                               i < ft.parts.size() - 1) {
                        const CppInfo pc = classify(ft.parts[i]);
                        context.push_back(pc.representable ? pc.cpp
                                                           : std::string("auto"));
                    } else {
                        context.push_back("auto");
                    }
                }
                context.resize(arrow.params.size(), "auto");
                if (!context.empty()) context[0] = handlePlainCpp;
                tupleParts.push_back(emitArrow(arrow, context));
            } else {
                const std::optional<Type> saved = expected_;
                expected_ = field->type;
                tupleParts.push_back(expr(entry));
                expected_ = saved;
            }
        }
    } else if (adaptersArg.kind == NodeKind::Identifier) {
        const std::string bindingText = expr(adaptersArg);
        for (const ObjectField& f : fields) {
            tupleParts.push_back("(" + bindingText + ")->" + mapIdent(f.name));
        }
    } else {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: SharedResource." + m.property +
                               "'s methods adapters must be an object literal "
                               "or a binding holding one");
        return "0.0";
    }
    std::string tupleType = "std::tuple<";
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i != 0) tupleType += ", ";
        tupleType += fields[i].cpp;
    }
    tupleType += ">";
    const std::string adaptersText = tupleType + "{" + joinStrings(tupleParts, ", ") + "}";
    // Carry the adapters tuple beside the runtime handle: the pair is this
    // handle's C++ spelling (classifySharedResource).
    return runtimeCall +
           ".then([cp3_sr_adapters = " + adaptersText +
           "](" + std::string(kRuntimeNs) + "SharedResourceHandle<" + valueCpp +
           "> cp3_sr_h) mutable { return std::make_pair(std::move(cp3_sr_h), "
           "cp3_sr_adapters); })";
}

std::string Generator::emitSharedResourceHandleCall(const CallExpr& c,
                                                    const MemberExpr& m) {
    if (!m.object) return std::string();
    const Type recvType = effectiveType(*m.object);
    if (!isSharedHandleType(recvType)) return std::string();
    const Type value = recvType.parts.front();
    const std::optional<Type> adapters = sharedAdaptersOf(recvType);
    const std::string recvText = expr(*m.object);
    const std::string rtExpr = adapters ? "cp3_sr.first" : "cp3_sr";

    needsSharedResource_ = true;
    needsEventLoop_ = true;

    if (m.optional) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: optional calls on a SharedResource "
                           "handle are not supported in v1");
        return "0.0";
    }

    // --- per-handle adapters (worker-local; they win over release and T) --
    if (adapters) {
        std::string structName;
        std::vector<ObjectField> fields;
        if (objectShapeOf(*adapters, structName, fields)) {
            std::size_t index = fields.size();
            for (std::size_t i = 0; i < fields.size(); ++i) {
                if (fields[i].name == m.property) index = i;
            }
            if (index < fields.size()) {
                std::string args;
                for (const std::string& a : emitPlainArgs(c)) {
                    if (!args.empty()) args += ", ";
                    args += a;
                }
                return "[&]() { auto cp3_sr = (" + recvText +
                       "); return std::get<" + std::to_string(index) +
                       ">(cp3_sr.second)(cp3_sr.first" +
                       (args.empty() ? std::string() : ", " + args) + "); }()";
            }
        }
    }

    // --- the default release -------------------------------------------------
    if (m.property == "release") {
        if (!c.arguments.empty()) {
            reportCodegenError(c, diagcode::kArityMismatch,
                               "arity mismatch: release() takes no arguments");
            return "0.0";
        }
        return "[&]() { auto cp3_sr = (" + recvText + "); " + rtExpr +
               ".release(); return ::cp3::runtime::undefined; }()";
    }

    // --- a forwarded T method --------------------------------------------------
    const Type callType = effectiveType(c);
    if (!isPromiseType(callType) || callType.parts.size() != 1 ||
        callType.parts.front().isUnknown() ||
        isAmbientType(callType.parts.front())) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: shared resource method '" +
                               m.property +
                               "' has no recorded result type to forward");
        return "0.0";
    }
    const Type resultType = callType.parts.front();
    // `undefined` and `void` are distinct spellings here and must not be
    // collapsed: an async T method declared Promise<undefined> keeps that
    // exact type through sema's flattening, and an adapter (or any
    // Promise<undefined>-typed context) naming the forwarded call expects
    // Promise<Undefined> - emitting Promise<void> fails C++ compilation
    // at the conversion. Only a genuine void result (sema wraps sync
    // void/undefined methods in Promise<void>) spells `void`.
    const bool undefinedResult = resultType.isUndefined();
    const bool voidResult = resultType.isVoid() || undefinedResult;
    const std::string resultCpp =
        undefinedResult ? classify(resultType).cpp
                        : (resultType.isVoid() ? std::string("void")
                                               : classify(resultType).cpp);
    if (resultCpp.empty()) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: shared resource method '" +
                               m.property +
                               "' result type has no C++ spelling to settle");
        return "0.0";
    }

    // The owner-thread call text over `cp3_sr_value`/`cp3_sr_a<N>`, and
    // whether the method itself is async (returns Promise<U> there).
    std::string callText;
    std::optional<Type> innerPromiseValue;
    bool valueParamsOnly = true;
    if (isNativeHandleType(value) && m.property == "isNull" &&
        c.arguments.empty()) {
        callText = "(cp3_sr_value == nullptr)";
    } else if (const ClassModel* cm = classModelOf(value)) {
        const ClassMemberModel* mem =
            findClassMemberChain(*cm, m.property, nullptr);
        if (mem == nullptr || !mem->isMethod || mem->isStatic) {
            callText.clear();
        } else {
            Type mtype = mem->type;
            if (!cm->typeParams.empty() &&
                cm->typeParams.size() == value.parts.size()) {
                mtype = detail::substituteTypeArgs(mtype, cm->typeParams,
                                                   value.parts);
            }
            if (mtype.kind == TypeKind::Function && !mtype.parts.empty() &&
                isPromiseType(mtype.parts.back())) {
                innerPromiseValue = promiseValue(mtype.parts.back());
            }
            if (mem->method != nullptr) {
                for (const auto& p : mem->method->params) {
                    if (!p) continue;
                    if (p->isRest || p->isRef) valueParamsOnly = false;
                }
            }
            std::string args;
            for (std::size_t i = 0; i < emitPlainArgs(c).size(); ++i) {
                if (i != 0) args += ", ";
                args += "cp3_sr_a" + std::to_string(i);
            }
            callText = "(cp3_sr_value)->" + mapIdent(m.property) + "(" + args +
                       ")";
        }
    } else {
        for (const NativeBinding& binding : options_.nativeBindings) {
            const NativeFunction* fnCls =
                findNativeClassMethod(binding.module, value, m.property);
            const NativeFunction* fnHandle =
                fnCls == nullptr
                    ? findNativeMethod(binding.module, value, m.property)
                    : nullptr;
            const NativeFunction* fn = fnCls != nullptr ? fnCls : fnHandle;
            if (fn == nullptr) continue;
            const std::size_t skip = fnHandle != nullptr ? 1 : 0;
            for (std::size_t i = skip; i < fn->params.size(); ++i) {
                if (fn->params[i].kind != NativeParamKind::Value) {
                    valueParamsOnly = false;
                }
            }
            if (fn->variadic || fn->scalarOutput ||
                fn->handleOutputZeroSuccess || fn->handleOutputVoid ||
                fn->copiesByteResult || !fn->unionOutput.empty() ||
                !fn->bufferRetentionGroup.empty() ||
                !fn->queuedCallbackStopCpp.empty() ||
                fn->functionTemplate || fn->macroOperator) {
                valueParamsOnly = false;
            }
            if (!valueParamsOnly) break;
            if (isPromiseType(fn->returnType)) {
                innerPromiseValue = promiseValue(fn->returnType);
            }
            std::string args;
            if (fnHandle != nullptr) args = "cp3_sr_value";
            for (std::size_t i = 0; i < emitPlainArgs(c).size(); ++i) {
                if (!args.empty()) args += ", ";
                args += "cp3_sr_a" + std::to_string(i);
            }
            const std::string plain =
                fnCls != nullptr
                    ? "(cp3_sr_value)->" + fn->cppName + "(" + args + ")"
                    : std::string(fn->cppName.starts_with("::") ? "" : "::") +
                          fn->cppName + "(" + args + ")";
            callText = nativeResultText(*fn, plain);
            break;
        }
    }

    if (callText.empty() || !valueParamsOnly) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: shared resource method '" +
                               m.property +
                               "' cannot be forwarded to the owner thread "
                               "in v1 (only user-class methods and "
                               "native-binding Value-parameter methods "
                               "forward; use a methods adapter or "
                               "release())");
        return "0.0";
    }
    if (innerPromiseValue &&
        (innerPromiseValue->isUnknown() || isAmbientType(*innerPromiseValue))) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: shared resource method '" +
                               m.property +
                               "' is async but its value type is not known");
        return "0.0";
    }

    // Caller-side argument evaluation into capture locals.
    const std::vector<std::string> plainArgs = emitPlainArgs(c);
    std::string argDecls;
    std::string captures = "cp3_sr_value";
    for (std::size_t i = 0; i < plainArgs.size(); ++i) {
        const std::string name = "cp3_sr_a" + std::to_string(i);
        argDecls += "auto " + name + " = (" + plainArgs[i] + "); ";
        captures += ", " + name;
    }

    // The owner-thread task body: run the call, then post the settlement
    // back to the caller's loop (which releases its external retain there).
    std::string settleOk =
        "cp3_sr_loop->postFromThread([cp3_sr_p, cp3_sr_result, cp3_sr_loop]() mutable { "
        "cp3_sr_p.fulfill(cp3_sr_result); cp3_sr_loop->releaseExternal(); });";
    if (undefinedResult) {
        settleOk =
            "cp3_sr_loop->postFromThread([cp3_sr_p, cp3_sr_loop]() mutable { "
            "cp3_sr_p.fulfill(::cp3::runtime::undefined); "
            "cp3_sr_loop->releaseExternal(); });";
    } else if (voidResult) {
        settleOk =
            "cp3_sr_loop->postFromThread([cp3_sr_p, cp3_sr_loop]() mutable { "
            "cp3_sr_p.fulfill(); cp3_sr_loop->releaseExternal(); });";
    }
    const std::string settleErr =
        "cp3_sr_loop->postFromThread([cp3_sr_p, cp3_sr_error, cp3_sr_loop]() mutable { "
        "cp3_sr_p.rejectWith(cp3_sr_error); cp3_sr_loop->releaseExternal(); });";
    std::string taskBody;
    if (innerPromiseValue) {
        const Type innerValue = *innerPromiseValue;
        std::string handler;
        if (innerValue.isVoid() || innerValue.isUndefined()) {
            handler =
                "cp3_sr_inner.then([cp3_sr_p, cp3_sr_loop, cp3_sr_pin]() mutable { " +
                settleOk +
                " }, [cp3_sr_p, cp3_sr_loop, cp3_sr_pin](::cp3::runtime::Thrown cp3_sr_error) mutable { " +
                settleErr + " });";
        } else {
            const std::string innerCpp = classify(innerValue).cpp;
            if (innerCpp.empty()) {
                reportCodegenError(c, diagcode::kTypeMismatch,
                                   "type mismatch: shared resource method '" +
                                       m.property +
                                       "' async value type has no C++ spelling");
                return "0.0";
            }
            handler =
                "cp3_sr_inner.then([cp3_sr_p, cp3_sr_loop, cp3_sr_pin](" + innerCpp +
                " cp3_sr_result) mutable { " + settleOk +
                " }, [cp3_sr_p, cp3_sr_loop, cp3_sr_pin](::cp3::runtime::Thrown cp3_sr_error) mutable { " +
                settleErr + " });";
        }
        // Hold the operation through settlement on both promise paths.
        taskBody = "auto cp3_sr_pin = std::make_shared<decltype(cp3_sr_guard)>("
                   "std::move(cp3_sr_guard)); auto cp3_sr_inner = " + callText + "; " + handler;
    } else if (voidResult) {
        taskBody = callText + "; " + settleOk;
    } else {
        taskBody = "auto cp3_sr_result = " + callText + "; " + settleOk;
    }

    return "[&]() -> ::cp3::runtime::Promise<" + resultCpp + "> { "
           "auto cp3_sr = (" +
           recvText +
           "); "
           "auto cp3_sr_p = ::cp3::runtime::Promise<" +
           resultCpp +
           ">::pending(); "
           "::cp3::runtime::EventLoop* cp3_sr_loop = "
           "&::cp3::runtime::currentLoop(); "
           "try { "
           "auto cp3_sr_rt = " +
           rtExpr +
           "; "
           "auto cp3_sr_value = cp3_sr_rt.value(); "
           "auto cp3_sr_guard = cp3_sr_rt.beginOpGuard(); "
           "if (!cp3_sr_guard) throw std::logic_error(\"cp3 "
           "shared_resource: method call on a released handle\"); " +
           argDecls +
           "cp3_sr_loop->retainExternal(); "
           "bool cp3_sr_posted = cp3_sr_rt.postToOwner([" +
           captures +
           ", cp3_sr_guard = std::move(cp3_sr_guard), cp3_sr_p, cp3_sr_loop]() mutable { "
           "try { " +
           taskBody +
           " } catch (...) { ::cp3::runtime::Thrown cp3_sr_error = "
           "::cp3::runtime::Thrown::fromCurrentException(); " +
           settleErr +
           " } }); "
           "if (!cp3_sr_posted) { cp3_sr_loop->releaseExternal(); throw "
           "std::logic_error(\"cp3 shared_resource: owner loop "
           "unavailable\"); } "
           "} catch (...) { cp3_sr_p.rejectWith("
           "::cp3::runtime::Thrown::fromCurrentException()); } "
           "return cp3_sr_p; }()";
}

std::string Generator::emitSharedResourceHandleMember(const MemberExpr& m) {
    if (!m.object) return std::string();
    const Type recvType = effectiveType(*m.object);
    if (isSharedHandleType(recvType)) {
        reportCodegenError(m, diagcode::kTypeMismatch,
                           "type mismatch: reading member '" + m.property +
                               "' off a SharedResource handle is not "
                               "supported in v1 (call the method, or "
                               "release() the handle)");
        return "0.0";
    }
    if (m.object->kind == NodeKind::Identifier &&
        sharedResourceCtorNames_.count(
            static_cast<const Identifier&>(*m.object).name) != 0) {
        reportCodegenError(m, diagcode::kTypeMismatch,
                           "type mismatch: SharedResource." + m.property +
                               " must be called directly in v1 (bound "
                               "statics are not supported)");
        return "0.0";
    }
    return std::string();
}

std::string Generator::emitSharedMemoryNew(const NewExpr& n) {
    const Type result = effectiveType(n);
    if (!isSharedMemoryType(result)) return {};
    needsSharedMemory_ = true;
    if (n.arguments.empty()) return "0";
    const std::optional<Type> saved = expected_;
    expected_.reset();
    const auto index = [&](const Expr& value) {
        return "::cp3::runtime::sharedMemoryIndex(" + expr(value) + ")";
    };
    std::string out;
    if (result.name == kSharedBufferType) {
        out = "::cp3::runtime::makeRef<::cp3::runtime::AtomicSharedBuffer>(" +
              index(*n.arguments[0]) + ")";
    } else {
        const CppInfo element = classify(result.parts[0]);
        out = "::cp3::runtime::makeRef<::cp3::runtime::SharedArray<" +
              element.cpp + ">>(" + expr(*n.arguments[0]);
        for (std::size_t i = 1; i < n.arguments.size(); ++i)
            out += ", " + index(*n.arguments[i]);
        out += ")";
    }
    expected_ = saved;
    return out;
}

std::string Generator::emitSharedMemoryMember(const MemberExpr& m) {
    if (m.object && effectiveType(*m.object).name == kAtomicsNamespace) {
        reportCodegenError(m, diagcode::kTypeMismatch,
                           "Atomics methods must be called directly");
        return "0";
    }
    if (!m.object || !isSharedMemoryType(effectiveType(*m.object))) return {};
    needsSharedMemory_ = true;
    return "(" + expr(*m.object) + ")->" + m.property + "()";
}

std::string Generator::emitAtomicsCall(const CallExpr& c, const MemberExpr& m) {
    if (!m.object || effectiveType(*m.object).name != kAtomicsNamespace)
        return {};
    needsSharedMemory_ = true;
    if (c.arguments.size() < 2) return "0";
    const Type array = effectiveType(*c.arguments[0]);
    if (!isSharedMemoryType(array) || array.parts.size() != 1) return "0";
    const std::optional<Type> saved = expected_;
    expected_.reset();
    std::string name = m.property;
    if (name == "and") name = "bitAnd";
    if (name == "or") name = "bitOr";
    if (name == "xor") name = "bitXor";
    std::string out = "::cp3::runtime::Atomics::" + name +
        "(*(" + expr(*c.arguments[0]) + "), ::cp3::runtime::sharedMemoryIndex(" +
        expr(*c.arguments[1]) + ")";
    expected_ = array.parts[0];
    for (std::size_t i = 2; i < c.arguments.size(); ++i)
        out += ", " + expr(*c.arguments[i]);
    expected_ = saved;
    return out + ")";
}

namespace {
constexpr const char* kMessageChannelType = "$messaging:Channel";
constexpr const char* kMessagePortType = "$messaging:Port";
constexpr const char* kBroadcastChannelType = "$messaging:Broadcast";

bool isMessagingValue(const Type& type) {
    return type.kind == TypeKind::Class &&
           (type.name == kMessageChannelType || type.name == kMessagePortType ||
            type.name == kBroadcastChannelType);
}

bool hasMessagePort(const Type& type) {
    if (type.name == kMessagePortType) return true;
    for (const Type& part : type.parts) if (hasMessagePort(part)) return true;
    if (type.kind == TypeKind::Object) {
        std::string shape;
        std::vector<ObjectField> fields;
        if (objectShapeOf(type, shape, fields)) {
            for (const ObjectField& field : fields)
                if (hasMessagePort(field.type)) return true;
        }
    }
    return false;
}
}  // namespace

namespace detail {
bool classifyMessaging(const Type& type, CppInfo& info) {
    if (!isMessagingValue(type)) return false;
    const bool broadcast = type.name == kBroadcastChannelType;
    if (type.parts.size() != (broadcast ? 1u : 2u)) return false;
    const char* name = broadcast ? "BroadcastChannelValue" :
        type.name == kMessagePortType ? "MessagePortValue" : "MessageChannelValue";
    std::vector<std::string> args;
    for (const Type& part : type.parts) {
        const auto arg = classify(part);
        if (!arg.representable || arg.shape == Shape::Void) return false;
        args.push_back(arg.cpp);
    }
    info.type = type;
    info.shape = Shape::ClassRef;
    info.representable = true;
    info.cpp = "::cp3::runtime::" + std::string(name) + "<" + joinStrings(args, ", ") + ">";
    return true;
}
}  // namespace detail

std::string Generator::emitMessagingNew(const NewExpr& n) {
    const Type type = effectiveType(n);
    if (!isMessagingValue(type)) return {};
    needsMessaging_ = true;
    needsEventLoop_ = true;
    for (const Type& payload : type.parts) {
        const std::string cpp = workerPayloadText(payload, namesp_);
        if ((cpp.empty() && !payload.isUndefined()) || cpp == "void" ||
            (type.name == kBroadcastChannelType && hasMessagePort(payload))) {
            reportCodegenError(n, diagcode::kTypeMismatch,
                               "messaging payload must be a copyable value; BroadcastChannel cannot transfer ports");
            return "0.0";
        }
    }
    const CppInfo result = classify(type);
    if (!result.representable) return "0.0";
    return result.cpp + "(" + (n.arguments.empty() ? std::string{} : expr(*n.arguments.front())) + ")";
}

std::string Generator::emitMessagingMember(const MemberExpr& m) {
    if (!m.object || !isMessagingValue(effectiveType(*m.object))) return {};
    needsMessaging_ = true;
    const Type type = effectiveType(*m.object);
    if (type.name == kMessageChannelType && (m.property == "port1" || m.property == "port2")) {
        return "(" + expr(*m.object) + ")." + m.property;
    }
    reportCodegenError(m, diagcode::kTypeMismatch, "messaging methods must be called directly");
    return "0.0";
}

std::string Generator::emitMessagingCall(const CallExpr& c, const MemberExpr& m) {
    if (!m.object) return {};
    const Type type = effectiveType(*m.object);
    if (!isMessagingValue(type) || type.parts.empty()) return {};
    needsMessaging_ = true;
    needsEventLoop_ = true;
    const std::string receiver = "(" + expr(*m.object) + ")";
    if (m.property == "on" && c.arguments.size() == 2 &&
        c.arguments.front()->kind == NodeKind::StringLiteral) {
        const std::string& event = static_cast<const StringLiteral&>(*c.arguments.front()).value;
        const Type payload = event == "error" ? Type::string() : type.parts.front();
        const Expr& listener = *c.arguments[1];
        if (listener.kind != NodeKind::ArrowFunction) {
            reportCodegenError(listener, diagcode::kTypeMismatch, "messaging listeners must be inline arrows");
            return "0.0";
        }
        const auto& arrow = static_cast<const ArrowFunction&>(listener);
        if (arrow.isAsync) {
            reportCodegenError(listener, diagcode::kTypeMismatch, "messaging listeners must be synchronous");
            return "0.0";
        }
        const auto info = classify(payload);
        if (!info.representable) return "0.0";
        return receiver + (event == "error" ? ".onError(" : ".onMessage(") +
               workerListenerLambda(arrow, info.cpp, payload, true) + ")";
    }
    if (m.property == "postMessage" && c.arguments.size() == 1) {
        const auto saved = expected_;
        expected_ = type.parts.back();
        const std::string value = expr(*c.arguments.front());
        expected_ = saved;
        return receiver + ".postMessage(" + value + ")";
    }
    if (m.property == "close" || m.property == "transfer") return receiver + "." + m.property + "()";
    return "0.0";
}

}  // namespace cp3
