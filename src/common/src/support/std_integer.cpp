// =============================================================================
// src/support/std_integer.cpp - the std integer width table.
//
// One row per semantic kind. The canonical id is what `Type::native` stores and
// what codegen spells, so every consumer of a kind agrees on one width.
// =============================================================================
#include "cp3/host/std_integer.hpp"

namespace cp3 {

namespace {

struct StdIntegerRow {
    StdIntegerKind kind;
    const char* id;
};

constexpr StdIntegerRow kRows[] = {
    {StdIntegerKind::Status, "u16"},
    {StdIntegerKind::Port, "u16"},
    {StdIntegerKind::Pid, "u32"},
    {StdIntegerKind::ExitCode, "i32"},
    {StdIntegerKind::Timestamp, "i64"},
    {StdIntegerKind::FileSize, "u64"},
    {StdIntegerKind::Length, "usize"},
    {StdIntegerKind::Index, "usize"},
    {StdIntegerKind::Count, "usize"},
    {StdIntegerKind::Checksum32, "u32"},
    {StdIntegerKind::Checksum64, "u64"},
    {StdIntegerKind::ByteValue, "u8"},
    {StdIntegerKind::SignedIndex, "isize"},
    {StdIntegerKind::CodeUnit, "u16"},
    {StdIntegerKind::CodePoint, "u32"},
};

const StdIntegerRow& rowOf(StdIntegerKind kind) noexcept {
    for (const StdIntegerRow& row : kRows) {
        if (row.kind == kind) return row;
    }
    return kRows[0];
}

}  // namespace

const char* stdIntegerNativeId(StdIntegerKind kind) noexcept {
    return rowOf(kind).id;
}

Type stdIntegerType(StdIntegerKind kind, TypeSystem ts) {
    if (ts == TypeSystem::TypeScript) return Type::number();
    return Type::native(stdIntegerNativeId(kind));
}

const char* stdIntegerSpelling(StdIntegerKind kind, TypeSystem ts) noexcept {
    if (ts == TypeSystem::TypeScript) return "number";
    return stdIntegerNativeId(kind);
}

}  // namespace cp3