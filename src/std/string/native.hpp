// =============================================================================
// src/std/string/native.hpp - `std/string` native backend row (D72).
//
// OWNERSHIP: the std/string family (src/std/string/**). One row of the D68
// native-package table. String methods need no import (D72 rule 1):
// src/std/string/include is always on the compiler include path
// (compilerIncludeRoots), so this row is the uniform table entry only and
// is never selected by an import.
//
// StringZilla (windows-x64 only today): the vendored pruned archive
// vendor/third_party/stringzilla/lib/windows-x64/libstringzilla.a (find.o +
// runtime_find.o) accelerates multi-byte byte search in cp3/std/string.hpp
// when CP3_STRING_STRINGZILLA is defined. The define and the archive link
// are atomic per platform: only the windows-x64 platform row carries both
// - its compileFlagsOverride replaces the row's (empty) top-level
// compileFlags for that platform, so the macro can never be defined
// without the archive on the link line, nor the archive linked without
// the macro. The other covered triples carry explicit no-op platform
// rows so this header compiles on the Horspool / string_view path there
// (the macro stays absent), including for an explicit import: a populated
// platforms list with no matching row is a hard build error for an
// imported row (applyNativePackages), not a silent fallback. Triples the
// target derivation does not name (windows-i686, linux-armv7,
// linux-ppc64le, ... - it yields only the four ids above or "", and the
// Clang arch it derives from is unbounded, so no finite row list could
// name them all and a row id such as "windows-i686" could never match)
// therefore still error for an import, but a row selected by content
// alone no-ops there instead (see the selection note below). No
// StringZilla include root is added: string.hpp declares the C
// prototypes itself and must not include stringzilla headers
// (vendor/third_party/stringzilla/INTEGRATION.md section 5.2 - under
// SZ_DYNAMIC_DISPATCH on Windows the declarations would expand to
// __declspec(dllexport)).
//
// Selection note: this row is selected by an explicit
// `import "std/string"` or, in applyNativePackages, by content (the
// includes/indexOf/... generated spellings, substring-matched - a user
// string literal containing such a spelling also selects it: harmless
// on covered triples, a no-op on unenumerated ones). Programs that
// merely use string methods without those spellings select no row and
// keep the pre-StringZilla search paths byte-for-byte.
// =============================================================================
#pragma once

#include "detail/native/native_packages.hpp"

namespace cp3::cli::detail {

inline const NativePackage kStringNativePackage{
    "std/string",
    {"src/std/string/include"},
    {},
    {},
    {},
    {},
    {},
    {{"windows-x64", {"vendor/third_party/stringzilla/lib/windows-x64"}, {"-lstringzilla"}, {"-DCP3_STRING_STRINGZILLA"}},
     {"windows-arm64", {}, {}},
     {"linux-x64", {}, {}},
     {"linux-arm64", {}, {}}},
};

}  // namespace cp3::cli::detail
