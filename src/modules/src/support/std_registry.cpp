// =============================================================================
// src/modules/src/support/std_registry.cpp - the known `std/...` module surfaces.
//
// OWNERSHIP: modules module (src/modules/**). Implements detail/std_registry.h.
//
// Source of truth: docs/standard-library/04-imported-std-modules.md. Only
// specifiers listed here resolve; named/default imports are validated against
// the surface. `std/collections` deliberately exports Map/Set but NOT Mutex
// (concurrency primitives are language-level, not importable). Specifiers
// absent from the table fail with the generic CP3601 unknown-module error,
// exactly like any other unknown specifier (`std/randomlib`); that includes
// the former module doors `std/data`, `std/buffer` and `std/events`, whose
// surfaces are language builtins now. Only `std/log` (removed, not a builtin)
// keeps a dedicated pointer via `removedModuleMessage`.
// =============================================================================
#include "detail/std_registry.h"

#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "cp3/std_modules.hpp"

namespace cp3::modules {

namespace {

struct StdModuleDef {
    const char* specifier;
    bool hasDefault;
    std::initializer_list<const char*> named;
};

const StdModuleDef kStdModules[] = {
    {"std/console", true, {}},
    {"std/json", true, {}},
    {"std/math", true, {}},
    {"std/fs", true, {}},
    {"std/io", true, {}},
    {"std/date", true, {}},
    {"std/process", true, {}},
    {"std/path", true, {}},
    {"std/os", true, {}},
    {"std/crypto", true, {}},
    {"std/network", true, {"fetch", "lookupAll", "lookup", "WebSocket", "WebSocketServer", "createServer", "tls", "Headers", "Request", "Response", "FormData", "AbortSignal", "AbortController", "static", "cors", "bodyLimit", "compression", "Router", "webserver", "cookieParser", "json", "urlencoded", "text", "raw", "multipart", "createTcpServer", "connectTcp", "TcpServer", "TcpSocket", "createUdpSocket", "UdpSocket", "createTlsServer", "connectTls", "TlsServer", "TlsSocket"}},
    {"std/network/fetch", false, {"fetch", "Headers", "Request", "Response", "FormData", "AbortSignal", "AbortController"}},
    {"std/network/websocket", false, {"WebSocket", "WebSocketServer"}},
    {"std/network/server", false, {"createServer", "tls", "Router", "webserver"}},
    {"std/network/middleware", false, {"static", "cors", "bodyLimit", "compression", "cookieParser", "json", "urlencoded", "text", "raw", "multipart"}},
    {"std/network/transport", false, {"lookup", "lookupAll", "createTcpServer", "connectTcp", "TcpServer", "TcpSocket", "createUdpSocket", "UdpSocket", "createTlsServer", "connectTls", "TlsServer", "TlsSocket", "tls"}},
    {"std/env", false, {"env"}},
    {"std/collections", false, {"Map", "Set", "LRUCache", "Queue", "Stack", "PriorityQueue", "RingBuffer", "BitSet", "MultiMap", "ConcurrentMap"}},
    {"std/url", true, {"URL", "URLSearchParams"}},
    {"std/time", true, {}},
    {"std/hash", true, {}},
    // std/concurrency (P0): the ambient Worker/Thread/parallel constructs
    // behind one named-import door (src/std/concurrency). The constructs are
    // keyed by compiler on the exact local names, so the exports are the
    // existing spellings themselves; std/worker is the worker-only alias
    // specifier for the same constructs (no std/worker module existed
    // before - the pre-existing path is the ambient Worker construct).
    {"std/concurrency", false, {"Worker", "Thread", "parallel", "SharedResource",
                                "SharedArrayBuffer", "SharedArray", "Atomics",
                                "MessageChannel", "MessagePort", "BroadcastChannel"}},
    {"std/worker", false, {"Worker", "Thread"}},

    {"std/text", false, {"TextEncoder", "TextDecoder"}},
    {"std/readline", true, {}},

    // Every std module also publishes its type names at "<module>/types", so
    // annotation positions can import them as types without pulling in the
    // runtime surface (`import { Connection } from "std/network/types"`).
    // The type entries mirror their runtimes exactly. std/collections/types
    // is deliberately absent: the collections family is TS-style ambient
    // (like Map/Set in TypeScript), so the extra facade would be dead weight.
    {"std/network/types", true, {"WebSocket", "WebSocketServer", "Headers", "Request", "Response", "FormData", "AbortSignal", "Router", "TlsSocket", "TlsServer", "TcpSocket", "TcpServer", "UdpSocket"}},
    {"std/url/types", true, {"URL", "URLSearchParams"}},
    {"std/date/types", true, {"Date"}},
    {"std/text/types", false, {"TextEncoder", "TextDecoder"}},
};

// The one specifier with a dedicated removal pointer: `std/log` was removed
// before v0.2 and is not a builtin, so the loader points at the replacement
// instead of the generic text. Former module doors whose surfaces became
// language builtins (`std/events`, `std/buffer`, `std/data`) are deliberately
// absent: importing them falls through to the generic CP3601 "cannot find
// module" error, the same as any unknown specifier.
struct RemovedModuleDef {
    const char* specifier;
    const char* message;
};

const RemovedModuleDef kRemovedModules[] = {
    {"std/log",
     "std/log was removed before v0.2: use console.log/console.info for "
     "logging output"},
};

const std::map<std::string, ExportSurface>& stdTable() {
    static const std::map<std::string, ExportSurface> table = [] {
        std::map<std::string, ExportSurface> result;
        for (const StdModuleDef& def : kStdModules) {
            ExportSurface surface;
            surface.hasDefault = def.hasDefault;
            for (const char* name : def.named) surface.named.insert(name);
            result.emplace(def.specifier, std::move(surface));
        }
        return result;
    }();
    return table;
}

}  // namespace

const ExportSurface* stdModuleSurface(std::string_view specifier) {
    const auto& table = stdTable();
    const auto it = table.find(std::string(specifier));
    return it == table.end() ? nullptr : &it->second;
}

const char* removedModuleMessage(std::string_view specifier) {
    for (const RemovedModuleDef& def : kRemovedModules) {
        if (std::string_view(def.specifier) == specifier) return def.message;
    }
    return nullptr;
}

}  // namespace cp3::modules

namespace cp3 {

// Public surface (cp3/std_modules.hpp): the specifier list the LSP completion
// offers inside `import ... from "|"`. Table order is the docs order.
std::vector<std::string> stdModuleSpecifiers() {
    std::vector<std::string> specifiers;
    for (const modules::StdModuleDef& def : modules::kStdModules) {
        specifiers.emplace_back(def.specifier);
    }
    return specifiers;
}

std::vector<std::string> stdModuleExportNames(const std::string& specifier) {
    std::vector<std::string> names;
    const modules::ExportSurface* surface = modules::stdModuleSurface(specifier);
    if (surface != nullptr) {
        names.assign(surface->named.begin(), surface->named.end());
    }
    return names;
}

}  // namespace cp3
