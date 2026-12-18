#pragma once

#include "cp3/core/types.hpp"

namespace cp3 {

inline constexpr const char* kSharedBufferType = "$concurrency:SharedArrayBuffer";
inline constexpr const char* kSharedArrayType = "$concurrency:SharedArray";
inline constexpr const char* kSharedBufferCtor = "$concurrency:SharedArrayBufferCtor";
inline constexpr const char* kSharedArrayCtor = "$concurrency:SharedArrayCtor";
inline constexpr const char* kAtomicsNamespace = "$concurrency:Atomics";

inline bool isSharedMemoryType(const Type& type) {
    return type.kind == TypeKind::Class &&
           (type.name == kSharedBufferType || type.name == kSharedArrayType);
}

inline bool isSharedIntegerType(const Type& type) {
    return type.isNative() &&
           (type.name == "i8" || type.name == "u8" ||
            type.name == "i16" || type.name == "u16" ||
            type.name == "i32" || type.name == "u32" ||
            type.name == "i64" || type.name == "u64");
}

}  // namespace cp3
