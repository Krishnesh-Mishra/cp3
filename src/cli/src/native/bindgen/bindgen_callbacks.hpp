#pragma once

#include <string_view>
#include <utility>

#include "native/bindgen/bindgen_internal.hpp"

namespace cp3::cli::native {

inline bool Binder::collectQueuedCallback(CXCursor cursor, std::string_view annotation,
                                         NativeFunction& fn) {
    const auto cFunction = [&](CXType type) {
        if (type.kind != CXType_FunctionProto || lib_.clang_isFunctionTypeVariadic(type)) return false;
        const auto convention = lib_.clang_getFunctionTypeCallingConv(type);
        return convention == CXCallingConv_C || convention == CXCallingConv_Default;
    };
    const auto voidContext = [&](CXType type) {
        type = lib_.clang_getCanonicalType(type);
        if (type.kind != CXType_Pointer) return false;
        const auto pointee = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(type));
        return pointee.kind == CXType_Void && typeSpelling(pointee) == "void";
    };
    const auto fail = [&](const char* reason) {
        rejectCursor(cursor, "function '" + qualifiedName(cursor) + "'", reason);
        return false;
    };

    const auto whitespace = annotation.find_first_not_of(" \t");
    if (whitespace == 0 || whitespace == std::string_view::npos) {
        return fail("queued_callback requires a stop function name");
    }
    annotation.remove_prefix(whitespace);
    const auto end = annotation.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_:");
    std::string stopName(annotation.substr(0, end));
    if (stopName.empty()) return fail("queued_callback requires a stop function name");
    if (stopName.starts_with("::")) {
        stopName.erase(0, 2);
    } else if (stopName.find("::") == std::string::npos) {
        const auto scope = fn.cppName.rfind("::");
        if (scope != std::string::npos) stopName.insert(0, fn.cppName.substr(0, scope + 2));
    }

    const auto start = lib_.clang_getCanonicalType(lib_.clang_getCursorType(cursor));
    if (!cFunction(start) || lib_.clang_getNumArgTypes(start) != 2 ||
        lib_.clang_getCanonicalType(lib_.clang_getResultType(start)).kind != CXType_Void ||
        !voidContext(lib_.clang_getArgType(start, 1))) {
        return fail("queued_callback needs void start(callback, void* context)");
    }
    const auto pointer = lib_.clang_getCanonicalType(lib_.clang_getArgType(start, 0));
    if (pointer.kind != CXType_Pointer) return fail("queued_callback requires a C function pointer");
    const auto callback = lib_.clang_getCanonicalType(lib_.clang_getPointeeType(pointer));
    if (!cFunction(callback) ||
        lib_.clang_getCanonicalType(lib_.clang_getResultType(callback)).kind != CXType_Void) {
        return fail("queued_callback needs a non-variadic C callback returning void");
    }
    const int count = lib_.clang_getNumArgTypes(callback);
    if (count < 1 || !voidContext(lib_.clang_getArgType(callback, count - 1))) {
        return fail("queued_callback needs a trailing void* context in the callback");
    }
    std::vector<Type> payload;
    for (int i = 0; i < count - 1; ++i) {
        const auto mapped = mapType(lib_.clang_getArgType(callback, i), false);
        if (!mapped.ok || !(mapped.type.isNative() || mapped.type.isNumber() ||
                            mapped.type.kind == TypeKind::Boolean || mapped.returnsCStr)) {
            return fail("queued_callback payload arguments must be supported C scalars or C strings");
        }
        payload.push_back(mapped.type);
    }

    // The stop declaration may appear after the start function in the SDK.
    const auto overloads = functionCounts_.find(stopName);
    if (overloads == functionCounts_.end() || overloads->second != 1) {
        return fail("queued_callback stop must name one non-overloaded SDK function");
    }
    struct StopSearch {
        Binder& binder;
        const std::string& name;
        CXType result{};
    } search{*this, stopName};
    lib_.clang_visitChildren(lib_.clang_getTranslationUnitCursor(translationUnit_),
        [](CXCursor candidate, CXCursor, CXClientData data) {
            auto& search = *static_cast<StopSearch*>(data);
            auto& binder = search.binder;
            const auto kind = binder.lib_.clang_getCursorKind(candidate);
            if (kind == CXCursor_Namespace || kind == CXCursor_LinkageSpec ||
                kind == CXCursor_UnexposedDecl) return CXChildVisit_Recurse;
            if (kind != CXCursor_FunctionDecl || binder.qualifiedName(candidate) != search.name ||
                !binder.inBoundHeader(candidate)) return CXChildVisit_Continue;
            search.result = binder.lib_.clang_getCanonicalType(binder.lib_.clang_getCursorType(candidate));
            return CXChildVisit_Break;
        }, &search);
    if (!cFunction(search.result) || lib_.clang_getNumArgTypes(search.result) != 1 ||
        lib_.clang_getCanonicalType(lib_.clang_getResultType(search.result)).kind != CXType_Void ||
        !voidContext(lib_.clang_getArgType(search.result, 0))) {
        return fail("queued_callback stop must have the signature void stop(void* context)");
    }

    NativeParam param;
    param.name = "callback";
    param.type = Type::function(std::move(payload), Type::undefined());
    param.kind = NativeParamKind::Callback;
    param.cppPointer = typeSpelling(pointer);
    fn.params.push_back(std::move(param));
    fn.returnType = nativeRecordType(module_.id, kNativeCallbackSubscriptionCppName);
    fn.queuedCallbackStopCpp = std::move(stopName);
    return true;
}

}  // namespace cp3::cli::native
