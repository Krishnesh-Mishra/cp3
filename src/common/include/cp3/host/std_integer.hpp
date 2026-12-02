// =============================================================================
// cp3/host/std_integer.hpp - the one semantic-width table for std integers.
//
// Every integer-valued standard-library result (and the matching parameters)
// has exactly one `StdIntegerKind`. The width is a property of the kind, never
// of the module: HTTP status codes and ports are `u16`, process ids `u32`,
// exit codes `i32`, timestamps `i64`, byte sizes `u64`, and collection
// lengths/indexes/counts `usize` (v0.3.0: a real cp3 type lowering to
// `std::size_t`, not an alias of `u64`).
//
// A TypeScript project keeps `number` for every kind, so existing code is
// unchanged. A native project gets the exact native width. Modules must not
// spell these types themselves: call `stdIntegerType` for the semantic type
// and `stdIntegerSpelling` for generated documentation, so typing and docs
// can never drift.
// =============================================================================
#pragma once

#include <string>

#include "cp3/core/types.hpp"
#include "cp3/host/options.hpp"

namespace cp3 {

enum class StdIntegerKind {
    Status,       // HTTP status code, WebSocket close code      -> u16
    Port,         // listen/bind port                            -> u16
    Pid,          // process or child-process id                 -> u32
    ExitCode,     // process exit status                         -> i32
    Timestamp,    // epoch milliseconds                          -> i64
    FileSize,     // byte counts that can exceed 2^32            -> u64
    Length,       // collection/string/buffer length             -> usize
    Index,        // collection/string index (non-negative)      -> usize
    Count,        // element/thread count                        -> usize
    Checksum32,   // 32-bit checksum (CRC-32, FNV-1a 32)         -> u32
    Checksum64,   // 64-bit checksum (FNV-1a 64)                 -> u64
    ByteValue,    // a single byte value (0-255), e.g. `byteAt`  -> u8
    SignedIndex,  // a signed index: -1 is meaningful           -> isize
    CodeUnit,     // one UTF-16 code unit (`charCodeAt`)         -> u16
    CodePoint,    // one Unicode scalar value (`codePointAt`)    -> u32
};

// The canonical native id behind a kind: "u8", "u16", "u32", "i32", "i64",
// "u64", "usize" or "isize".
const char* stdIntegerNativeId(StdIntegerKind kind) noexcept;

// The semantic type of one kind in a project's mode: `number` for a TypeScript
// project, the native width above for a native one.
Type stdIntegerType(StdIntegerKind kind, TypeSystem ts);

// The spelling generated documentation shows: "number", "u16", "i64",
// "usize", "isize", ...
const char* stdIntegerSpelling(StdIntegerKind kind, TypeSystem ts) noexcept;

}  // namespace cp3