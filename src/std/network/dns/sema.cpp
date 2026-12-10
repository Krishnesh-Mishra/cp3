// =============================================================================
// src/std/network/dns/sema.cpp - `std/network` dns.lookup(hostname) typing.
//
// OWNERSHIP: the std/network/dns family (src/std/network/dns/**). This unit
// owns the whole dns.lookup surface, previously scattered across
// src/std/network/codegen/sema.cpp (the `networkMember` "lookup" row, the
// `tryInferNetworkCall` "lookup" arm and the `tryInferNetworkMemberCall`
// `dns.lookup` arm). The three spellings are preserved, now dispatched to
// the hooks below (WIRING.md):
//
//   * named import   lookup(hostname)        -> tryInferDnsCall
//   * default import dns.lookup(hostname)    -> tryInferDnsMemberCall
//   * namespace      network.lookup(host)    -> dnsMember (via
//                      stdNamespaceMember's "network" row) +
//                      tryInferDnsMemberCall for the call site
//
// All three type as (hostname: string) => Promise<string>: the runtime
// (dns/runtime/runtime_dns_lookup.cpp) resolves the first address as text
// over libuv getaddrinfo, the same resolution fetch drives
// (runtime_fetch_io.cpp). A call with anything but exactly one argument is
// a program error here (kArityMismatch), not a codegen skip: the runtime
// has no hostname to resolve.
// =============================================================================
#include "detail/analyzer.h"

#include <optional>
#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

namespace {

/// `(hostname: string) => Promise<string>`: the one documented shape.
Type dnsLookupType() {
    return Type::function({Type::string()}, promiseOf(Type::string()));
}

/// `(hostname: string) => Promise<string[]>`: every resolved address.
Type dnsLookupAllType() {
    return Type::function({Type::string()},
                          promiseOf(Type::array(Type::string())));
}

}  // namespace

std::optional<Type> Analyzer::dnsMember(const std::string& prop) {
    // `network.lookup(hostname)` / `dns.lookup(hostname)` member reads.
    if (prop == "lookup") return dnsLookupType();
    if (prop == "lookupAll") return dnsLookupAllType();
    return std::nullopt;
}

bool Analyzer::tryInferDnsCall(CallExpr& call, const Identifier& id,
                               Type& out) {
    // Named import: `lookup(hostname)`.
    if (id.name == "lookup") {
        inferArgs(call);
        if (call.arguments.size() != 1 || !call.arguments.front()) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "dns.lookup(hostname) takes exactly one argument");
        }
        out = promiseOf(Type::string());
        return true;
    }
    // Named import: `lookupAll(hostname)` -> Promise<string[]>.
    if (id.name == "lookupAll") {
        inferArgs(call);
        if (call.arguments.size() != 1 || !call.arguments.front()) {
            report(diagcode::kArityMismatch, anchorSpan(call.span),
                   "dns.lookupAll(hostname) takes exactly one argument");
        }
        out = promiseOf(Type::array(Type::string()));
        return true;
    }
    return false;
}

bool Analyzer::tryInferDnsMemberCall(CallExpr& call, MemberExpr& m,
                                     Type& out) {
    // `dns.lookup(hostname)` / `network.lookup(hostname)`: the ambient
    // std/network default-import bindings. A user value named `dns` /
    // `network` shadows the std surface and is never claimed here.
    if ((m.property != "lookup" && m.property != "lookupAll") ||
        m.object == nullptr ||
        m.object->kind != NodeKind::Identifier) {
        return false;
    }
    const auto& id = static_cast<const Identifier&>(*m.object);
    if (id.name != "dns" && id.name != "network") return false;
    Binding binding;
    if (!lookup(id.name, binding) || !binding.isAmbient) return false;
    inferArgs(call);
    if (call.arguments.size() != 1 || !call.arguments.front()) {
        report(diagcode::kArityMismatch, anchorSpan(call.span),
               m.property == "lookupAll"
                   ? "dns.lookupAll(hostname) takes exactly one argument"
                   : "dns.lookup(hostname) takes exactly one argument");
    }
    out = m.property == "lookupAll"
              ? promiseOf(Type::array(Type::string()))
              : promiseOf(Type::string());
    return true;
}

std::vector<std::string> dnsMemberNames() { return {"lookup", "lookupAll"}; }

StdMemberDoc dnsMemberDoc(const std::string& member, TypeSystem) {
    if (member == "lookup") {
        return {"lookup(hostname: string): Promise<string>",
                "Resolves `hostname` over libuv getaddrinfo (the same "
                "resolution `fetch` drives) and fulfils with the first "
                "address as text. Rejects with an `Error` when the "
                "hostname cannot be resolved. This is the resolution a "
                "`connectTcp` host goes through."};
    }
    if (member == "lookupAll") {
        return {"lookupAll(hostname: string): Promise<string[]>",
                "Resolves `hostname` over libuv getaddrinfo "
                "(AF_UNSPEC) and fulfils with every address as text, "
                "deduplicated by address text in resolver order (IPv4 "
                "and IPv6 may both appear). Rejects with an `Error` "
                "when the hostname cannot be resolved."};
    }
    return {};
}

}  // namespace cp3
